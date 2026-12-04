#pragma once

#include "services/generators.h"
#include <stdint.h>

// New job (specs/10-new-jobs.md §4 to §6): the form's values for each generator, the values kept
// on the display SD, and Create: the job written on a worker task, then made the chosen job.
//
//   create() -> WRITING -> (the main loop) the working folder cleared, the file moved in,
//               JobService::chooseNew() -> DONE (takeDone() once) | FAILED (error())
class NewJobService {
public:
    enum State { IDLE, WRITING, FAILED };

    // The form opens: the kept values the first time (or the defaults), each switch at its
    // default every time (§6)
    static void open(int gen);
    // The texts as typed and the switches, for the form and the generator's calls
    static const Generators::Text *texts(int gen);
    static const bool *switches(int gen);
    static void setText(int gen, int field, const char *text);
    static void setSwitch(int gen, int i, bool on);
    // Every field to its default text, every switch to its default (§4: no confirm)
    static void defaults(int gen);

    // Why no new job can be made now, or null: a job runs, no display SD, the display busy
    static const char *reason();
    // §5; false (and nothing started) when reason() or a field's message says no
    static bool create(int gen);
    static State state();
    static const char *error();
    // The job was made and chosen (once)
    static bool takeDone();

    // Where the values are kept
    static const char *const VALUES_PATH;

    // Call from the main loop
    static void poll();
};
