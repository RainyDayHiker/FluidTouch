#pragma once

#include "gcode/io.h"
#include <stddef.h>
#include <stdint.h>

// The generators: jobs made from a few values with no file to start from (specs/10-new-jobs.md).
// One common interface for the form and the flow (§7); per generator an adapter over its typed
// library calls. Every text shown comes from the library (§1): nothing here but the mapping.
namespace Generators {

const int MAX_FIELDS = 12;
const int MAX_SWITCHES = 2;
const size_t TEXT_LEN = 33;  // a field's text as typed: 32 characters and the end (Entry::DECIMAL_LEN)
typedef char Text[TEXT_LEN];

struct Field {
    const char *id;           // "width": the kept values' key
    const char *label;        // "Width (X)"
    const char *unit;         // "mm", "% of bit"
    bool advanced;            // in the fold
    const char *defaultText;  // "100"
};

struct Switch {
    const char *id;
    const char *label;     // "Probe the surface for Z zero"
    bool defaultOn;
    uint32_t turnsOff;     // the fields it turns off when off: a bit per field (1 << i)
};

class Generator {
public:
    virtual ~Generator() {}
    virtual const char *id() const = 0;           // "surfacing"
    virtual const char *title() const = 0;        // "New Surfacing Job": the form, the picker's row
    virtual const char *description() const = 0;
    virtual const char *bitLine() const = 0;
    virtual const char *advancedTitle() const = 0;
    // The set-up text for the switches' states
    virtual void setupText(const bool *switches, char *out, size_t outLen) const = 0;

    virtual int fieldCount() const = 0;
    virtual Field field(int i) const = 0;
    // The field's limits, as the library words them ("Between 1 and 3000 mm"), for the keypad
    virtual const char *limitsText(int i) const = 0;
    virtual int switchCount() const = 0;
    virtual Switch switchInfo(int i) const = 0;

    // Each field's message for the texts and switches (null where there's none); a bit per
    // field with one, 0 when the job can be made
    virtual uint32_t messages(const Text *texts, const bool *switches, const char **out) const = 0;
    // The summary and the file name; false while a field has a message
    virtual bool plan(const Text *texts, const bool *switches, char *summary, size_t summaryLen, char *name,
                      size_t nameLen) const = 0;
    // The job through `writer`; its write buffer from `arena` (4 KB or more)
    virtual gcode::Status write(const Text *texts, const bool *switches, gcode::ByteWriter &writer,
                                gcode::Arena arena) const = 0;
    // The arena write() needs
    virtual size_t writeArena() const = 0;
};

int count();
const Generator &at(int i);
// The index of the generator with this id, or -1
int find(const char *id);

}  // namespace Generators
