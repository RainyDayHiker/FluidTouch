#include "services/outline_service.h"
#include "gcode/outline.h"
#include "services/file_service.h"
#include "services/job_service.h"
#include "services/machine_service.h"
#include "services/preview_service.h"
#include "services/sd_reader.h"
#include "services/sd_writer.h"
#include <Arduino.h>
#include <SD.h>
#include <stdio.h>
#include <string.h>

namespace {

using Item = TransformService::Item;
using State = OutlineService::State;

const int MAX_ITEMS = 16;  // the outline's report has each rule at most once (CNC-Tools 13 §4)
const char *const LOCAL_FILE = "/lrt/work/outline.gcode";

volatile State current = OutlineService::IDLE;
bool viewOn = false;
uint32_t viewReady = 0;  // the preview's readyGeneration the view was checked for

Item items[MAX_ITEMS];
int itemTotal = 0;
uint32_t reportGen = 0;
Item emptyItem = {};

// The warning rules confirmed for this job (14 §1, as D108)
const int MAX_RULES = 16;
char confirmed[MAX_RULES][16];
int confirmedCount = 0;

char noticeText[120] = "";
char summaryText[192] = "";
char errorText[120] = "";
bool readyFlag = false;

// Run outline: the file on the worker task, then the upload
volatile bool taskRunning = false;
volatile bool taskDone = false;
volatile int taskStatus = 0;  // gcode::Status
volatile uint32_t generation = 0;
bool lent = false;
bool giveBackLater = false;
char sourceName[FileService::NAME_LEN] = "";
char remoteName[FileService::NAME_LEN] = "";

void copy(char *out, size_t outLen, const char *text) {
    strncpy(out, text, outLen - 1);
    out[outLen - 1] = '\0';
}

void giveBack() {
    if (lent) PreviewService::returnArena();
    lent = false;
}

bool recorded(const char *rule) {
    for (int i = 0; i < confirmedCount; i++) {
        if (strcmp(confirmed[i], rule) == 0) return true;
    }
    return false;
}

const char *statusText(gcode::Status s) {
    switch (s) {
        case gcode::Status::OutOfMemory: return "No outline: the job is too large for the outline's memory.";
        case gcode::Status::Cancelled: return "No outline: its analysis was cancelled.";
        case gcode::Status::WriteError: return "The display SD could not be written.";
        case gcode::Status::NotSupported: return "No outline: a corner is out of range.";
        default: return "No outline for this job.";
    }
}

// The report copied with each line's text read at its offset, as the transforms' (13 §3.1)
void copyReport() {
    gcode::Report report;
    itemTotal = 0;
    if (!PreviewService::outlineReport(report)) return;
    File f = SD.open(PreviewService::localPath(), FILE_READ);
    for (uint32_t i = 0; i < report.count && itemTotal < MAX_ITEMS; i++) {
        const gcode::Issue &is = report.issues[i];
        if (is.severity == gcode::Severity::Info) continue;
        Item &it = items[itemTotal++];
        it = {};
        it.line = is.line;
        it.blocking = is.severity == gcode::Severity::Blocking;
        copy(it.rule, sizeof(it.rule), is.ruleId ? is.ruleId : "");
        size_t rl = is.reason.length < sizeof(it.reason) - 1 ? is.reason.length : sizeof(it.reason) - 1;
        memcpy(it.reason, is.reason.data, rl);
        it.reason[rl] = '\0';
        if (f && is.length && f.seek((uint32_t)is.offset)) {
            const size_t room = sizeof(it.code) - 4;
            size_t want = is.length < room ? is.length : room;
            int got = f.read((uint8_t *)it.code, want);
            if (got < 0) got = 0;
            it.code[got] = '\0';
            for (int c = 0; c < got; c++) {
                if (it.code[c] == '\t') it.code[c] = ' ';
            }
            if (is.length > room) strcat(it.code, "\xE2\x80\xA6");
        }
    }
    if (f) f.close();
    reportGen++;
}

bool allRecorded() {
    for (int i = 0; i < itemTotal; i++) {
        if (!items[i].blocking && !recorded(items[i].rule)) return false;
    }
    return true;
}

void record() {
    for (int i = 0; i < itemTotal; i++) {
        if (items[i].blocking || recorded(items[i].rule) || confirmedCount >= MAX_RULES) continue;
        copy(confirmed[confirmedCount++], sizeof(confirmed[0]), items[i].rule);
    }
}

void turnOn() {
    gcode::OutlineResult r;
    PreviewService::outlineLoops(r);
    copy(summaryText, sizeof(summaryText), r.summary);
    viewOn = true;
    viewReady = PreviewService::readyGeneration();
    current = OutlineService::IDLE;
}

// §1's checks on the current outline: on, or the blocked list, the confirm, or a notice (off)
void check() {
    viewReady = PreviewService::readyGeneration();
    gcode::Status s = PreviewService::outlineStatus();
    if (s == gcode::Status::Blocked) {
        viewOn = false;
        copyReport();
        current = OutlineService::BLOCKED;
        return;
    }
    if (s != gcode::Status::Ok) {
        viewOn = false;
        copy(noticeText, sizeof(noticeText), statusText(s));
        return;
    }
    gcode::OutlineResult r;
    PreviewService::outlineLoops(r);
    if (r.empty) {
        viewOn = false;
        copy(noticeText, sizeof(noticeText), "No cutting moves found.");
        return;
    }
    copyReport();
    if (!allRecorded()) {
        viewOn = false;
        current = OutlineService::CONFIRM;
        return;
    }
    turnOn();
}

struct Work {
    uint32_t generation;
};

void task(void *param) {
    Work *work = (Work *)param;
    gcode::Status s = gcode::Status::WriteError;
    uint32_t t0 = millis();
    if (!SD.exists("/lrt")) SD.mkdir("/lrt");
    if (!SD.exists(PreviewService::WORK_FOLDER)) SD.mkdir(PreviewService::WORK_FOLDER);
    uint64_t bytes = 0;
    {
        SdWriter writer(LOCAL_FILE);
        if (writer.ok()) {
            gcode::OutlineResult r;
            s = PreviewService::writeOutline(writer, sourceName, r);
            bytes = writer.written();
            if (!writer.close() && s == gcode::Status::Ok) s = gcode::Status::WriteError;
        }
    }
    Serial.printf("OutlineService: wrote %s for %s: status %d, %llu bytes, %lu ms\n", LOCAL_FILE, sourceName, (int)s,
                  (unsigned long long)bytes, (unsigned long)(millis() - t0));
    if (s != gcode::Status::Ok) SD.remove(LOCAL_FILE);
    if (work->generation == generation) {
        taskStatus = (int)s;
        taskDone = true;
    }
    delete work;
    taskRunning = false;
    vTaskDelete(nullptr);
}

}  // namespace

bool OutlineService::on() { return viewOn; }
OutlineService::State OutlineService::state() { return current; }
int OutlineService::itemCount() { return itemTotal; }
const TransformService::Item &OutlineService::item(int i) { return i >= 0 && i < itemTotal ? items[i] : emptyItem; }
uint32_t OutlineService::reportGeneration() { return reportGen; }
const char *OutlineService::summary() { return viewOn ? summaryText : ""; }
const char *OutlineService::error() { return errorText; }

bool OutlineService::takeReady() {
    bool r = readyFlag;
    readyFlag = false;
    return r;
}

const char *OutlineService::takeNotice() {
    static char out[sizeof(noticeText)];
    if (!noticeText[0]) return nullptr;
    copy(out, sizeof(out), noticeText);
    noticeText[0] = '\0';
    return out;
}

const char *OutlineService::busyReason() {
    if (current == WRITING || current == UPLOADING) return "Wait for the outline's upload.";
    if (!JobService::choice().set) return "Choose a job first.";
    if (TransformService::state() != TransformService::IDLE) return "Wait for the transform to finish.";
    switch (PreviewService::state()) {
        case PreviewService::READY: break;
        case PreviewService::NO_CARD: return "No outline without the display SD.";
        case PreviewService::FETCHING:
        case PreviewService::ANALYSING:
        case PreviewService::WAITING_FOR_JOB: return "Wait for the preview.";
        default: return "The job has no preview to outline.";
    }
    if (PreviewService::busy()) return "Wait for the preview.";
    return nullptr;
}

void OutlineService::toggle() {
    if (viewOn) {
        viewOn = false;
        return;
    }
    if (busyReason()) return;
    if (current == FAILED) current = IDLE;
    if (current != IDLE) return;
    check();
}

void OutlineService::proceed() {
    if (current != CONFIRM) return;
    record();
    turnOn();
}

void OutlineService::discard() {
    if (current == CONFIRM || current == BLOCKED) current = IDLE;
}

const char *OutlineService::runReason() {
    if (!viewOn) return "Turn Outline on first.";
    if (MachineService::jobActive() || JobService::active()) return "Not while a job runs.";
    if (!MachineService::online()) return "Not connected to the controller.";
    JobService::Prep prep = JobService::prep();
    if (prep == JobService::PREP_UPLOADING || prep == JobService::PREP_CONFIRM_REPLACE || FileService::displayCardBusy() ||
        FileService::uploadState() != FileService::UPLOAD_IDLE) {
        return "Wait for the upload to finish.";
    }
    return busyReason();
}

void OutlineService::run() {
    if (runReason()) return;
    gcode::Arena a;
    if (!PreviewService::lendArena(a)) {
        copy(errorText, sizeof(errorText), "Wait for the preview.");
        current = FAILED;
        return;
    }
    lent = true;
    TransformService::netName(sourceName, sizeof(sourceName));
    size_t n = gcode::outlineCheckName(sourceName, strlen(sourceName), remoteName, sizeof(remoteName));
    if (n == 0 || n >= sizeof(remoteName)) copy(remoteName, sizeof(remoteName), "outline.gcode");
    errorText[0] = '\0';
    taskDone = false;
    taskRunning = true;
    Work *work = new Work{generation};
    // Core 0, like the other worker tasks (02 §7)
    if (xTaskCreatePinnedToCore(task, "outline", 12288, work, 1, nullptr, 0) != pdPASS) {
        delete work;
        taskRunning = false;
        giveBack();
        copy(errorText, sizeof(errorText), "The outline task could not start.");
        current = FAILED;
        return;
    }
    current = WRITING;
}

void OutlineService::cancel() {
    if (current == UPLOADING) {
        FileService::cancelUpload();
        current = IDLE;
    } else if (current == CONFIRM || current == BLOCKED) {
        discard();
    }
    // WRITING: about 12 KB, done in moments; not cancelled
}

float OutlineService::progress() {
    if (current != UPLOADING) return 0;
    uint32_t total = FileService::uploadTotal();
    return total ? (float)FileService::uploadSent() / (float)total : 0;
}

void OutlineService::clear() {
    generation = generation + 1;
    viewOn = false;
    confirmedCount = 0;
    itemTotal = 0;
    noticeText[0] = '\0';
    if (current == UPLOADING) FileService::cancelUpload();
    if (taskRunning) {
        giveBackLater = lent;
    } else {
        giveBack();
    }
    current = IDLE;
}

void OutlineService::poll() {
    if (giveBackLater && !taskRunning) {
        giveBackLater = false;
        giveBack();
    }
    if (current == WRITING && taskDone && !taskRunning) {
        taskDone = false;
        giveBack();
        gcode::Status s = (gcode::Status)taskStatus;
        if (s != gcode::Status::Ok) {
            copy(errorText, sizeof(errorText), statusText(s));
            current = FAILED;
            return;
        }
        // An older outline of that name is replaced without asking (D110)
        FileService::upload(LOCAL_FILE, true, remoteName);
        current = UPLOADING;
        return;
    }
    if (current == UPLOADING) {
        switch (FileService::uploadState()) {
            case FileService::UPLOAD_DONE:
                JobService::readyOutline(FileService::uploadedPath(), FileService::uploadedName(),
                                         (int32_t)FileService::uploadTotal());
                FileService::clearUpload();
                readyFlag = true;
                current = IDLE;
                break;
            case FileService::UPLOAD_FAILED:
                copy(errorText, sizeof(errorText), FileService::uploadError());
                FileService::clearUpload();
                current = FAILED;
                break;
            case FileService::UPLOAD_IDLE:
                current = IDLE;  // cancelled
                break;
            default:
                break;
        }
        return;
    }
    // A new analysis while on (a transform, Undo): its own outline, checked again (14 §1)
    if (viewOn && current == IDLE && PreviewService::readyGeneration() != viewReady) {
        PreviewService::State ps = PreviewService::state();
        if (ps == PreviewService::READY && !PreviewService::busy() && TransformService::state() == TransformService::IDLE) {
            check();
        } else if (ps != PreviewService::READY && ps != PreviewService::ANALYSING && ps != PreviewService::FETCHING) {
            viewOn = false;
        }
    }
}
