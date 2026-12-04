#pragma once

#include "services/transform_service.h"
#include <stdint.h>

// The Outline Check on the chosen job (specs/14-outline.md, D110, D111): the Outline view's
// toggle and the warning rules confirmed for this job, and Run outline: the file written from
// the outline PreviewService holds, uploaded under the library's name for it, then made Run's
// job, marked as an outline check. The job itself doesn't change.
//
//   toggle() -> [BLOCKED | CONFIRM] -> on
//   run()    -> WRITING -> UPLOADING -> Run's start panel (JobService::readyOutline)
class OutlineService {
public:
    enum State { IDLE, BLOCKED, CONFIRM, WRITING, UPLOADING, FAILED };

    // The view is on
    static bool on();
    static State state();
    // The view can be switched: the preview READY and idle, no transform running; nullptr or why
    static const char *busyReason();
    // On to off, or off to on through §1's checks (a notice, the blocked list or the confirm)
    static void toggle();

    // BLOCKED and CONFIRM: the report, in the transforms' form (13 §3)
    static int itemCount();
    static const TransformService::Item &item(int i);
    static uint32_t reportGeneration();
    // CONFIRM: Show outline; BLOCKED or CONFIRM: Close / Cancel
    static void proceed();
    static void discard();

    // A notice for the status bar (no outline, no cutting moves), once; nullptr when none
    static const char *takeNotice();
    // The warnings line's text while on: the outline's summary
    static const char *summary();

    // Run outline (§2): online, no job running, the view on and nothing else going on
    static const char *runReason();
    static void run();
    static void cancel();
    // True once after Run outline made the outline Run's job: time to show Run
    static bool takeReady();
    // FAILED: why; dismissed by the next run() or toggle()
    static const char *error();
    // WRITING or UPLOADING: 0..1
    static float progress();

    // Another file chosen: off, and the confirmed rules go
    static void clear();

    // Call from the main loop
    static void poll();
};
