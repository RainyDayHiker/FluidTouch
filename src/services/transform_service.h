#pragma once

#include <stddef.h>
#include <stdint.h>

// Rotate and Flip on the chosen job (specs/13-transforms.md): the steps, their net result, the
// warning rules confirmed for this job, and the check and apply on the worker task. The original
// file is never written: each step is a new file in /lrt/work/steps/, then analysed for the
// preview by PreviewService.
//
//   start(kind) -> CHECKING -> [BLOCKED | CONFIRM] -> APPLYING -> ANALYSING -> IDLE
class TransformService {
public:
    enum Kind { ROTATE_CCW, ROTATE_CW, FLIP_H, FLIP_V };
    enum State { IDLE, CHECKING, BLOCKED, CONFIRM, APPLYING, ANALYSING };

    static const int MAX_STEPS = 8;
    static const int MAX_ITEMS = 200;  // the library's report cap

    // One issue of the report, as the dialogs show it (13 §3)
    struct Item {
        uint32_t line;
        bool blocking;
        bool choice;      // W-FLIP: answered with Flip only
        char rule[16];
        char code[72];    // the line's text, cut with "…"
        char reason[320];  // the library's text (the longest in the golden set is 246 bytes), cut with "…"
    };

    // Online is not needed; no job running, the preview ready, nothing else on the worker
    static bool canTransform();
    static const char *busyReason();

    static void start(Kind kind);
    static State state();
    static Kind kind();
    // "Rotate 90° CW", "Flip horizontally"
    static const char *title(Kind kind);
    // 0..1 over the check, the apply and the result's analysis
    static float progress();
    // Checking, applying, or analysing a new step (not an Undo's analysis)
    static bool makingStep();
    static void cancel();

    // BLOCKED and CONFIRM: the report
    static int itemCount();
    static const Item &item(int i);
    static uint32_t omitted();
    static bool hasChoice();
    // Changes with each new report, to fill the dialog once
    static uint32_t reportGeneration();
    // CONFIRM: Continue (or Flip only); BLOCKED or CONFIRM: Close / Cancel
    static void proceed();
    static void discard();

    // Steps (13 §4)
    static int steps();
    // A step to go back to (after a 9th step, not past the oldest kept); canUndo() also now
    static bool undoable();
    static bool canUndo();
    static void undo();
    // The name the job is uploaded under: the original's with the net result's suffix
    static void netName(char *out, size_t outLen);
    // "Rotated", "Flipped", "Rotated and flipped"; empty without steps
    static const char *netWord();
    // The current step's file on the display SD (with steps)
    static const char *currentPath();
    // The warnings line's text: the last step's summary, "No changes", or why it failed
    static const char *line();
    static bool lineIsError();

    // Another file is chosen: the steps and the confirmed rules go
    static void clear();

    // Call from the main loop
    static void poll();

private:
    static void loadCurrent();
};
