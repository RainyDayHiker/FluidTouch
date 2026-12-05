#include "services/new_job_service.h"
#include "services/file_service.h"
#include "services/job_service.h"
#include "services/machine_service.h"
#include "services/outline_service.h"
#include "services/preview_service.h"
#include "services/sd_writer.h"
#include "services/transform_service.h"
#include <Arduino.h>
#include <SD.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const char *const NewJobService::VALUES_PATH = "/lrt/new-job-values.txt";

namespace {

using Generators::MAX_FIELDS;
using Generators::MAX_SWITCHES;
using Generators::Text;

const int MAX_GENERATORS = 4;
// Written here first, moved into the working folder once whole (§5): the chosen job and its
// preview stay as they are until then
const char *const TEMP_PATH = "/lrt/new-job.tmp";

struct Values {
    Text texts[MAX_FIELDS];
    bool switches[MAX_SWITCHES];
};
Values session[MAX_GENERATORS];  // the form's, kept until a restart (§4 Close)
Values kept[MAX_GENERATORS];     // as last created, or read from the file (§6)
bool sessionSet[MAX_GENERATORS] = {};
bool keptRead = false;

volatile NewJobService::State current = NewJobService::IDLE;
char errorText[120] = "";
bool doneFlag = false;

// The task's work, and its result for the main loop
struct Work {
    int gen;
    Values values;
};
Work work;
volatile bool taskRunning = false;
volatile bool taskDone = false;
volatile int taskStatus = 0;  // gcode::Status
volatile uint64_t taskBytes = 0;
char doneName[FileService::NAME_LEN] = "";

void copy(char *out, size_t outLen, const char *text) {
    strncpy(out, text, outLen - 1);
    out[outLen - 1] = '\0';
}

void toDefaults(int gen, Values &v) {
    const Generators::Generator &g = Generators::at(gen);
    for (int i = 0; i < g.fieldCount() && i < MAX_FIELDS; i++) copy(v.texts[i], sizeof(v.texts[i]), g.field(i).defaultText);
    for (int i = 0; i < g.switchCount() && i < MAX_SWITCHES; i++) v.switches[i] = g.switchInfo(i).defaultOn;
}

// The kept values: one line a field, "<generator>.<field>=<text>"; a missing field keeps its
// default, a line for a field the generator no longer has is ignored (§6)
void readKept() {
    keptRead = true;
    for (int gen = 0; gen < Generators::count() && gen < MAX_GENERATORS; gen++) toDefaults(gen, kept[gen]);
    if (!FileService::displayCardReady()) return;
    File f = SD.open(NewJobService::VALUES_PATH, FILE_READ);
    if (!f) return;
    char line[128];
    int n = 0;
    auto take = [&]() {
        line[n] = '\0';
        n = 0;
        char *eq = strchr(line, '=');
        char *dot = strchr(line, '.');
        if (!eq || !dot || dot > eq) return;
        *dot = '\0';
        *eq = '\0';
        int gen = Generators::find(line);
        if (gen < 0 || gen >= MAX_GENERATORS) return;
        const Generators::Generator &g = Generators::at(gen);
        for (int i = 0; i < g.fieldCount() && i < MAX_FIELDS; i++) {
            if (strcmp(g.field(i).id, dot + 1) == 0) copy(kept[gen].texts[i], sizeof(kept[gen].texts[i]), eq + 1);
        }
    };
    while (f.available()) {
        int c = f.read();
        if (c < 0) break;
        if (c == '\n') {
            take();
        } else if (c != '\r' && n + 1 < (int)sizeof(line)) {
            line[n++] = (char)c;
        }
    }
    if (n) take();
    f.close();
}

// On the worker task (02 §7)
bool writeKept() {
    File f = SD.open(NewJobService::VALUES_PATH, FILE_WRITE);
    if (!f) return false;
    bool ok = true;
    for (int gen = 0; gen < Generators::count() && gen < MAX_GENERATORS; gen++) {
        const Generators::Generator &g = Generators::at(gen);
        for (int i = 0; i < g.fieldCount() && i < MAX_FIELDS; i++) {
            ok = f.printf("%s.%s=%s\n", g.id(), g.field(i).id, kept[gen].texts[i]) > 0 && ok;
        }
    }
    f.close();
    return ok;
}

void task(void *) {
    uint32_t t0 = millis();
    gcode::Status s = gcode::Status::WriteError;
    uint64_t bytes = 0;
    if (!SD.exists("/lrt")) SD.mkdir("/lrt");
    if (!writeKept()) Serial.printf("NewJobService: %s could not be written\n", NewJobService::VALUES_PATH);
    const Generators::Generator &g = Generators::at(work.gen);
    void *arena = malloc(g.writeArena());
    if (!arena) {
        s = gcode::Status::OutOfMemory;
    } else {
        SdWriter writer(TEMP_PATH);
        if (writer.ok()) {
            s = g.write(work.values.texts, work.values.switches, writer, gcode::Arena{arena, g.writeArena()});
            bytes = writer.written();
            if (!writer.close() && s == gcode::Status::Ok) s = gcode::Status::WriteError;
        }
        free(arena);
    }
    if (s != gcode::Status::Ok) SD.remove(TEMP_PATH);
    Serial.printf("NewJobService: %s: status %d, %llu bytes in %lu ms\n", doneName, (int)s, (unsigned long long)bytes,
                  (unsigned long)(millis() - t0));
    taskStatus = (int)s;
    taskBytes = bytes;
    taskDone = true;
    taskRunning = false;
    vTaskDelete(nullptr);
}

void fail(const char *text) {
    copy(errorText, sizeof(errorText), text);
    current = NewJobService::FAILED;
}

}  // namespace

void NewJobService::open(int gen) {
    if (gen < 0 || gen >= Generators::count() || gen >= MAX_GENERATORS) return;
    if (!keptRead) readKept();
    if (!sessionSet[gen]) {
        session[gen] = kept[gen];
        sessionSet[gen] = true;
    }
    // Switches open at their default every time: a new piece is never cut at an old Z zero (§6)
    Values d;
    toDefaults(gen, d);
    memcpy(session[gen].switches, d.switches, sizeof(d.switches));
    if (current == FAILED) current = IDLE;
}

const Generators::Text *NewJobService::texts(int gen) { return session[gen].texts; }
const bool *NewJobService::switches(int gen) { return session[gen].switches; }

void NewJobService::setText(int gen, int field, const char *text) {
    if (field >= 0 && field < MAX_FIELDS) copy(session[gen].texts[field], sizeof(Text), text);
}

void NewJobService::setSwitch(int gen, int i, bool on) {
    if (i >= 0 && i < MAX_SWITCHES) session[gen].switches[i] = on;
}

void NewJobService::defaults(int gen) { toDefaults(gen, session[gen]); }

const char *NewJobService::reason() {
    if (MachineService::jobActive() || JobService::active()) return "Not while a job runs.";
    if (!FileService::displayCardReady()) return "A new job is written to the display SD first. Insert a card.";
    if (current == WRITING) return "Wait for the job to be written.";
    if (TransformService::state() != TransformService::IDLE) return "Wait for the transform to finish.";
    OutlineService::State os = OutlineService::state();
    JobService::Prep prep = JobService::prep();
    if (os == OutlineService::WRITING || os == OutlineService::UPLOADING || prep == JobService::PREP_UPLOADING ||
        prep == JobService::PREP_CONFIRM_REPLACE || FileService::displayCardBusy()) {
        return "Wait for the upload to finish.";
    }
    if (PreviewService::busy()) return "Wait for the preview.";
    return nullptr;
}

bool NewJobService::create(int gen) {
    if (gen < 0 || gen >= Generators::count() || reason()) return false;
    const Generators::Generator &g = Generators::at(gen);
    const char *messages[MAX_FIELDS] = {};
    if (g.messages(session[gen].texts, session[gen].switches, messages)) return false;
    char summary[160];
    if (!g.plan(session[gen].texts, session[gen].switches, summary, sizeof(summary), doneName, sizeof(doneName))) {
        return false;
    }
    // Kept as typed, on Create only (§6); the switches aren't kept
    memcpy(kept[gen].texts, session[gen].texts, sizeof(kept[gen].texts));
    work.gen = gen;
    work.values = session[gen];
    errorText[0] = '\0';
    taskDone = false;
    taskRunning = true;
    // Core 0, like the other worker tasks (02 §7)
    if (xTaskCreatePinnedToCore(task, "newjob", 8192, nullptr, 1, nullptr, 0) != pdPASS) {
        taskRunning = false;
        fail("The task could not start.");
        return false;
    }
    current = WRITING;
    return true;
}

NewJobService::State NewJobService::state() { return current; }
const char *NewJobService::error() { return errorText; }

bool NewJobService::takeDone() {
    bool d = doneFlag;
    doneFlag = false;
    return d;
}

void NewJobService::poll() {
    if (current != WRITING || !taskDone || taskRunning) return;
    gcode::Status s = (gcode::Status)taskStatus;
    if (s != gcode::Status::Ok) {
        taskDone = false;
        fail(s == gcode::Status::OutOfMemory ? "Not enough memory to write the job." : "The display SD could not be written.");
        return;
    }
    // The chosen job's preview lets go of the working folder before it is cleared (§5)
    if (PreviewService::busy()) return;
    taskDone = false;
    TransformService::clear();
    OutlineService::clear();
    PreviewService::clear();
    char path[FileService::PATH_LEN];
    FileService::join(path, sizeof(path), PreviewService::WORK_FOLDER, doneName);
    if (!PreviewService::clearWork() || !SD.rename(TEMP_PATH, path)) {
        SD.remove(TEMP_PATH);
        fail("The display SD's working folder could not be written.");
        return;
    }
    JobService::chooseNew(path, doneName, (int32_t)taskBytes, Generators::at(work.gen).title());
    current = IDLE;
    doneFlag = true;
}
