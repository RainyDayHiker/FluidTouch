#include "services/transform_service.h"
#include "gcode/transform.h"
#include "services/file_service.h"
#include "services/job_service.h"
#include "services/machine_service.h"
#include "services/preview_service.h"
#include "services/sd_reader.h"
#include "services/sd_writer.h"
#include <Arduino.h>
#include <SD.h>
#include <esp_heap_caps.h>
#include <stdio.h>
#include <string.h>

namespace {

using Kind = TransformService::Kind;
using State = TransformService::State;
using Item = TransformService::Item;

struct Step {
    uint8_t slot;      // /lrt/work/steps/<slot>.gcode, 1 to MAX_STEPS
    uint8_t rotation;  // net: quarter turns CW
    bool mirrored;     // net: then mirrored in X
    char summary[192];
};

volatile State current = TransformService::IDLE;
Kind currentKind = TransformService::ROTATE_CW;

// The report (13 §3), copied out of the arena
Item *itemList = nullptr;
int itemCountValue = 0;
uint32_t omittedValue = 0;
bool choiceValue = false;
uint32_t reportGen = 0;
Item emptyItem = {};

// The steps (13 §4)
Step history[TransformService::MAX_STEPS];
int stepCount = 0;
// A 9th step dropped the oldest: Undo stops at the oldest kept (13 §4)
bool dropped = false;
char lineText[192] = "";
bool lineError = false;

// The warning rules confirmed for this job (13 §3.2, CNC-Tools 05 §4)
const int MAX_RULES = 24;
char confirmed[MAX_RULES][16];
int confirmedCount = 0;

// The work on the worker task: written by the task, read by the main loop
volatile bool taskRunning = false;
volatile bool cancelFlag = false;
volatile uint32_t generation = 0;  // clear() moves it on; an older task's results are dropped
SdReader *volatile activeReader = nullptr;
volatile int phase = 0;  // 0 check, 1 apply: for the bar
bool lent = false;       // the preview's arena is ours
bool giveBackLater = false;  // cleared while a task ran: returned when it ends
gcode::Arena arena = {nullptr, 0};
gcode::CheckedTransform checked = {nullptr, 0};

// What the task leaves for poll()
enum class Outcome { None, Blocked, Checked, Applied, NoChanges, Failed, Cancelled };
volatile Outcome outcome = Outcome::None;
bool hadWarnings = false;
char outcomeText[192] = "";
char outcomeSummary[192] = "";
char sourcePath[FileService::PATH_LEN] = "";
char targetPath[FileService::PATH_LEN] = "";
// The step being made
Step making = {};
// ANALYSING: of a new step (Cancel drops it), or of an earlier one after Undo
bool analysingNew = false;

void copy(char *out, size_t outLen, const char *text) {
    strncpy(out, text, outLen - 1);
    out[outLen - 1] = '\0';
}

void setLine(const char *text, bool error) {
    copy(lineText, sizeof(lineText), text);
    lineError = error;
}

gcode::TransformKind libraryKind(Kind k) {
    switch (k) {
        case TransformService::ROTATE_CCW: return gcode::TransformKind::RotateCCW;
        case TransformService::ROTATE_CW: return gcode::TransformKind::RotateCW;
        case TransformService::FLIP_H: return gcode::TransformKind::FlipH;
        default: return gcode::TransformKind::FlipV;
    }
}

const char *statusText(gcode::Status s) {
    switch (s) {
        case gcode::Status::ReadError: return "The display SD could not be read.";
        case gcode::Status::WriteError: return "The display SD could not be written.";
        case gcode::Status::OutOfMemory: return "Not enough memory for this transform.";
        case gcode::Status::Refused: return "The file is not a text file.";
        case gcode::Status::FileChanged: return "The file changed during the transform; try again.";
        case gcode::Status::NotSupported: return "That choice is not supported yet.";
        default: return "The transform failed.";
    }
}

// The net result after one more step (13 §4). A placement is "rotate r quarter turns CW, then
// mirror in X if m". Rot R: r+1, or r-1 when mirrored; Rot L the reverse; Flip H: m changes;
// Flip V (Flip H after a half turn): m changes and r+2.
void compose(uint8_t &r, bool &m, Kind k) {
    int rot = r;
    switch (k) {
        case TransformService::ROTATE_CW: rot += m ? 3 : 1; break;
        case TransformService::ROTATE_CCW: rot += m ? 1 : 3; break;
        case TransformService::FLIP_H: m = !m; break;
        case TransformService::FLIP_V:
            m = !m;
            rot += 2;
            break;
    }
    r = (uint8_t)(rot % 4);
}

const char *suffix(uint8_t r, bool m) {
    static const char *const plain[4] = {"", ".r90", ".r180", ".r270"};
    static const char *const mirrored[4] = {".fh", ".r90.fh", ".fv", ".r90.fv"};
    return m ? mirrored[r & 3] : plain[r & 3];
}

void stepPath(char *out, size_t outLen, uint8_t slot) {
    snprintf(out, outLen, "%s/%u.gcode", PreviewService::STEPS_FOLDER, (unsigned)slot);
}

bool ensureFolder(const char *path) { return SD.exists(path) || SD.mkdir(path); }

bool recorded(const char *rule) {
    for (int i = 0; i < confirmedCount; i++) {
        if (strcmp(confirmed[i], rule) == 0) return true;
    }
    return false;
}

// Every warning in the report was confirmed before for this job (13 §3.2); W-FLIP asks always
bool allRecorded() {
    if (omittedValue || choiceValue) return false;
    for (int i = 0; i < itemCountValue; i++) {
        if (!itemList[i].blocking && !recorded(itemList[i].rule)) return false;
    }
    return true;
}

void record() {
    for (int i = 0; i < itemCountValue; i++) {
        const Item &it = itemList[i];
        if (it.blocking || it.choice || recorded(it.rule) || confirmedCount >= MAX_RULES) continue;
        copy(confirmed[confirmedCount++], sizeof(confirmed[0]), it.rule);
    }
}

// The report copied out of the arena, with each line's text read at its offset (13 §3.1)
void copyReport(const gcode::Report &report, const char *path) {
    int n = 0;
    bool anyChoice = false;
    File f = SD.open(path, FILE_READ);
    for (uint32_t i = 0; i < report.count && n < TransformService::MAX_ITEMS; i++) {
        const gcode::Issue &is = report.issues[i];
        if (is.severity == gcode::Severity::Info) continue;  // only in the summary (CNC-Tools 05 §3)
        Item &it = itemList[n++];
        it.line = is.line;
        it.blocking = is.severity == gcode::Severity::Blocking;
        it.choice = is.hasChoices;
        anyChoice = anyChoice || is.hasChoices;
        copy(it.rule, sizeof(it.rule), is.ruleId ? is.ruleId : "");
        const size_t keep = sizeof(it.reason) - 4;  // room for "…"
        size_t rl = is.reason.length < keep ? is.reason.length : keep;
        memcpy(it.reason, is.reason.data, rl);
        it.reason[rl] = '\0';
        if (is.reason.length > keep) strcat(it.reason, "\xE2\x80\xA6");
        it.code[0] = '\0';
        if (f && f.seek((uint32_t)is.offset)) {
            const size_t room = sizeof(it.code) - 4;  // "…" is 3 bytes
            size_t want = is.length < room ? is.length : room;
            int got = f.read((uint8_t *)it.code, want);
            if (got < 0) got = 0;
            it.code[got] = '\0';
            for (int c = 0; c < got; c++) {
                if (it.code[c] == '\t') it.code[c] = ' ';
            }
            if (is.length > room) strcat(it.code, "\xE2\x80\xA6");
        }
        if ((n & 15) == 0) SdReader::yieldNow();
    }
    if (f) f.close();
    itemCountValue = n;
    omittedValue = report.omitted;
    choiceValue = anyChoice;
}

struct Work {
    uint32_t generation;
    Kind kind;
    bool apply;  // false: check(); true: applyChecked() from that check
};

bool onProgress(void *, uint32_t, uint64_t) { return !cancelFlag; }

void task(void *param) {
    Work *work = (Work *)param;
    const uint32_t gen = work->generation;
    Outcome result = Outcome::Failed;
    char text[192] = "";

    File f = SD.open(sourcePath, FILE_READ);
    if (!f) {
        copy(text, sizeof(text), "The job's file is not on the display SD.");
    } else {
        SdReader reader(f, &cancelFlag);
        if (!reader.ok()) {
            copy(text, sizeof(text), "Not enough memory to read the job.");
        } else {
            gcode::TransformOptions options;
            options.progress = onProgress;
            activeReader = &reader;
            uint32_t t0 = millis();
            if (!work->apply) {
                phase = 0;
                gcode::Report report = {};
                gcode::Status s = gcode::check(reader, libraryKind(work->kind), options, arena, report, checked);
                activeReader = nullptr;
                if (reader.cancelled() || s == gcode::Status::Cancelled) {
                    result = Outcome::Cancelled;
                } else if (s != gcode::Status::Ok) {
                    copy(text, sizeof(text), statusText(s));
                } else {
                    Serial.printf("TransformService: check %s: %lu issues (%lu more), blocked %d, warnings %d, "
                                  "arena %lu bytes, %lu ms\n",
                                  sourcePath, (unsigned long)report.count, (unsigned long)report.omitted,
                                  (int)report.blocked, (int)report.warnings, (unsigned long)report.arenaUsed,
                                  (unsigned long)(millis() - t0));
                    copyReport(report, sourcePath);
                    hadWarnings = report.warnings;
                    result = report.blocked ? Outcome::Blocked : Outcome::Checked;
                }
            } else {
                phase = 1;
                ensureFolder("/lrt");
                ensureFolder(PreviewService::WORK_FOLDER);
                ensureFolder(PreviewService::STEPS_FOLDER);
                SdWriter writer(targetPath);
                gcode::TransformResult tr = {};
                gcode::Status s = gcode::Status::WriteError;
                if (writer.ok()) {
                    s = gcode::applyChecked(reader, writer, checked, gcode::FlipChoice::FlipOnly, options, arena, tr);
                }
                activeReader = nullptr;
                bool closed = writer.close();
                if (reader.cancelled() || s == gcode::Status::Cancelled) {
                    result = Outcome::Cancelled;
                } else if (s == gcode::Status::Ok && !closed) {
                    copy(text, sizeof(text), statusText(gcode::Status::WriteError));
                } else if (s != gcode::Status::Ok) {
                    copy(text, sizeof(text), statusText(s));
                } else if (tr.linesChanged == 0) {
                    result = Outcome::NoChanges;
                } else {
                    result = Outcome::Applied;
                    copy(outcomeSummary, sizeof(outcomeSummary), tr.summary);
                }
                Serial.printf("TransformService: apply to %s: status %d, %lu of %lu lines changed, %llu bytes, %lu ms\n",
                              targetPath, (int)s, (unsigned long)tr.linesChanged, (unsigned long)tr.lineCount,
                              (unsigned long long)writer.written(), (unsigned long)(millis() - t0));
                if (result != Outcome::Applied) SD.remove(targetPath);
            }
        }
    }
    if (gen == generation) {
        copy(outcomeText, sizeof(outcomeText), text);
        outcome = result;
    }
    delete work;
    taskRunning = false;
    vTaskDelete(nullptr);
}

bool startTask(Kind kind, bool apply) {
    cancelFlag = false;
    outcome = Outcome::None;
    taskRunning = true;
    Work *work = new Work{generation, kind, apply};
    // Core 0, like the other worker tasks (02 §7)
    if (xTaskCreatePinnedToCore(task, "transform", 16384, work, 1, nullptr, 0) != pdPASS) {
        delete work;
        taskRunning = false;
        return false;
    }
    return true;
}

void giveBack() {
    if (lent) PreviewService::returnArena();
    lent = false;
}

// The current step's file analysed again for the preview (Undo, or a step dropped)
void analyseCurrent() {
    const JobService::Choice &c = JobService::choice();
    if (stepCount == 0) {
        if (c.card == FileService::CARD_CONTROLLER) {
            PreviewService::loadCopy(c.path, c.name, c.size);
        } else {
            PreviewService::load(c.card, c.path, c.name, c.size);
        }
    } else {
        char path[FileService::PATH_LEN], name[FileService::NAME_LEN];
        stepPath(path, sizeof(path), history[stepCount - 1].slot);
        TransformService::netName(name, sizeof(name));
        PreviewService::loadStep(path, name);
    }
}

void applyNow() {
    // A 9th step takes the oldest one's slot (13 §4): that step is gone from now on
    if (stepCount == TransformService::MAX_STEPS) {
        memmove(&history[0], &history[1], sizeof(Step) * (TransformService::MAX_STEPS - 1));
        stepCount--;
        dropped = true;
    }
    stepPath(targetPath, sizeof(targetPath), making.slot);
    if (!startTask(currentKind, true)) {
        giveBack();
        setLine("The transform task could not start.", true);
        current = TransformService::IDLE;
        return;
    }
    current = TransformService::APPLYING;
}

}  // namespace

// --- The service ---------------------------------------------------------------------------

TransformService::State TransformService::state() { return current; }
TransformService::Kind TransformService::kind() { return currentKind; }
int TransformService::itemCount() { return itemCountValue; }
const TransformService::Item &TransformService::item(int i) {
    return itemList && i >= 0 && i < itemCountValue ? itemList[i] : emptyItem;
}
uint32_t TransformService::omitted() { return omittedValue; }
bool TransformService::hasChoice() { return choiceValue; }
uint32_t TransformService::reportGeneration() { return reportGen; }
int TransformService::steps() { return stepCount; }
const char *TransformService::line() { return lineText; }
bool TransformService::lineIsError() { return lineError; }

const char *TransformService::title(Kind k) {
    switch (k) {
        case ROTATE_CCW: return "Rotate 90\xC2\xB0 CCW";
        case ROTATE_CW: return "Rotate 90\xC2\xB0 CW";
        case FLIP_H: return "Flip horizontally";
        default: return "Flip vertically";
    }
}

const char *TransformService::busyReason() {
    if (MachineService::jobActive() || JobService::active()) return "Not while a job runs.";
    if (current != IDLE || taskRunning) return "Wait for the transform to finish.";
    if (!JobService::choice().set) return "Choose a job first.";
    JobService::Prep prep = JobService::prep();
    if (prep == JobService::PREP_UPLOADING || prep == JobService::PREP_CONFIRM_REPLACE || FileService::displayCardBusy()) {
        return "Wait for the upload to finish.";
    }
    switch (PreviewService::state()) {
        case PreviewService::READY: break;
        case PreviewService::NO_CARD: return "No preview without the display SD.";
        case PreviewService::FETCHING:
        case PreviewService::ANALYSING:
        case PreviewService::WAITING_FOR_JOB: return "Wait for the preview.";
        default: return "The job has no preview to transform.";
    }
    if (PreviewService::busy() || !PreviewService::segments()) return "Wait for the preview.";
    return nullptr;
}

bool TransformService::canTransform() { return busyReason() == nullptr; }

void TransformService::start(Kind k) {
    if (!canTransform()) return;
    currentKind = k;
    making = {};
    if (stepCount) {
        making.rotation = history[stepCount - 1].rotation;
        making.mirrored = history[stepCount - 1].mirrored;
    }
    compose(making.rotation, making.mirrored, k);
    if (making.rotation == 0 && !making.mirrored) {
        // Back to none: the original itself, not a file rounded twice (13 §4)
        Serial.printf("TransformService: %s brings the job back to the original\n", title(k));
        stepCount = 0;
        dropped = false;
        setLine("Back to the original file.", false);
        analysingNew = false;
        analyseCurrent();
        current = ANALYSING;
        return;
    }
    making.slot = stepCount ? (uint8_t)(history[stepCount - 1].slot % MAX_STEPS + 1) : 1;
    if (!itemList) itemList = (Item *)heap_caps_malloc(sizeof(Item) * MAX_ITEMS, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!itemList || !PreviewService::lendArena(arena)) {
        setLine(itemList ? "Wait for the preview." : "Not enough memory for this transform.", true);
        return;
    }
    lent = true;
    copy(sourcePath, sizeof(sourcePath), PreviewService::localPath());
    itemCountValue = 0;
    omittedValue = 0;
    choiceValue = false;
    if (!startTask(k, false)) {
        giveBack();
        setLine("The transform task could not start.", true);
        return;
    }
    current = CHECKING;
}

void TransformService::proceed() {
    if (current != CONFIRM) return;
    record();
    applyNow();
}

void TransformService::discard() {
    if (current != CONFIRM && current != BLOCKED) return;
    giveBack();
    current = IDLE;
}

void TransformService::cancel() {
    if (current == CHECKING || current == APPLYING) {
        cancelFlag = true;
    } else if (current == ANALYSING) {
        PreviewService::cancel();
    } else if (current == CONFIRM || current == BLOCKED) {
        discard();
    }
}

bool TransformService::makingStep() {
    return current == CHECKING || current == APPLYING || (current == ANALYSING && analysingNew);
}

bool TransformService::undoable() { return stepCount > (dropped ? 1 : 0); }
bool TransformService::canUndo() { return undoable() && current == IDLE && !PreviewService::busy(); }

void TransformService::undo() {
    if (!canUndo() || MachineService::jobActive() || JobService::active()) return;
    stepCount--;
    setLine(stepCount ? history[stepCount - 1].summary : "", false);
    analysingNew = false;
    analyseCurrent();
    current = ANALYSING;
}

void TransformService::netName(char *out, size_t outLen) {
    const char *name = JobService::choice().name;
    const char *dot = strrchr(name, '.');
    size_t base = dot && dot != name ? (size_t)(dot - name) : strlen(name);
    const char *sfx = stepCount ? suffix(history[stepCount - 1].rotation, history[stepCount - 1].mirrored) : "";
    snprintf(out, outLen, "%.*s%s%s", (int)base, name, sfx, name + base);
}

const char *TransformService::netWord() {
    if (!stepCount) return "";
    const Step &s = history[stepCount - 1];
    if (!s.mirrored) return "Rotated";
    return s.rotation == 0 ? "Flipped" : "Rotated and flipped";
}

const char *TransformService::currentPath() {
    static char path[FileService::PATH_LEN];
    if (!stepCount) return "";
    stepPath(path, sizeof(path), history[stepCount - 1].slot);
    return path;
}

float TransformService::progress() {
    // Five passes: the check's two, the apply's one, the result's analysis's two (13 §2)
    float f = 0;
    if (current == CHECKING || current == APPLYING) {
        SdReader *r = activeReader;
        uint64_t total = r ? r->fileSize() : 0;
        float in = total && r ? (float)r->position() / (float)total : 0;
        if (in > 1) in = 1;
        int pass = current == APPLYING ? 2 : (r && r->passes() >= 2 ? 1 : 0);
        f = ((float)pass + in) / 5.0f;
    } else if (current == ANALYSING) {
        f = analysingNew ? (3.0f + 2.0f * PreviewService::progress()) / 5.0f : PreviewService::progress();
    }
    return f;
}

void TransformService::clear() {
    generation = generation + 1;
    if (taskRunning) {
        cancelFlag = true;
        giveBackLater = lent;
    } else {
        giveBack();
    }
    stepCount = 0;
    dropped = false;
    confirmedCount = 0;
    itemCountValue = 0;
    setLine("", false);
    current = IDLE;
}

void TransformService::poll() {
    if (giveBackLater && !taskRunning) {
        giveBackLater = false;
        giveBack();
    }
    if ((current == CHECKING || current == APPLYING) && !taskRunning && outcome != Outcome::None) {
        Outcome o = outcome;
        outcome = Outcome::None;
        if (current == CHECKING) {
            switch (o) {
                case Outcome::Blocked:
                    reportGen++;
                    current = BLOCKED;
                    return;
                case Outcome::Checked:
                    if (hadWarnings && !allRecorded()) {
                        reportGen++;
                        current = CONFIRM;
                    } else {
                        applyNow();
                    }
                    return;
                case Outcome::Cancelled:
                    giveBack();
                    current = IDLE;
                    return;
                default:
                    giveBack();
                    setLine(outcomeText, true);
                    current = IDLE;
                    return;
            }
        }
        // APPLYING
        giveBack();
        switch (o) {
            case Outcome::Applied:
                copy(making.summary, sizeof(making.summary), outcomeSummary);
                history[stepCount++] = making;
                setLine(making.summary, false);
                analysingNew = true;
                analyseCurrent();
                current = ANALYSING;
                return;
            case Outcome::NoChanges:
                setLine("No changes", false);
                break;
            case Outcome::Cancelled:
                break;
            default:
                setLine(outcomeText, true);
                break;
        }
        current = IDLE;
        return;
    }
    if (current == ANALYSING) {
        PreviewService::State ps = PreviewService::state();
        if (ps == PreviewService::READY && !PreviewService::busy()) {
            current = IDLE;
        } else if (ps == PreviewService::CANCELLED && !PreviewService::busy()) {
            if (analysingNew) {
                // Cancel during the result's analysis drops the step (13 §2)
                stepCount--;
                setLine(stepCount ? history[stepCount - 1].summary : "", false);
                analysingNew = false;
                analyseCurrent();
            } else {
                current = IDLE;
            }
        } else if (ps == PreviewService::FAILED || ps == PreviewService::NO_CARD || ps == PreviewService::NONE) {
            current = IDLE;
        }
    }
}

void TransformService::loadCurrent() { analyseCurrent(); }
