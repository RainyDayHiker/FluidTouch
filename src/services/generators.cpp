#include "services/generators.h"
#include "gcode/surfacing.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

namespace Generators {
namespace {

using gcode::SurfacingField;
using gcode::SurfacingParams;

// --- New Surfacing Job (CNC-Tools 15 §20, §22, §23) ------------------------------------------

class Surfacing final : public Generator {
public:
    const char *id() const override { return "surfacing"; }
    const char *title() const override { return gcode::surfacingForm().title; }
    const char *description() const override { return gcode::surfacingForm().description; }
    const char *bitLine() const override { return gcode::surfacingForm().bitLine; }
    const char *advancedTitle() const override { return gcode::surfacingForm().advancedTitle; }

    void setupText(const bool *switches, char *out, size_t outLen) const override {
        const gcode::SurfacingForm &f = gcode::surfacingForm();
        snprintf(out, outLen, "%s %s", f.setup, switches[0] ? f.probeSetup : f.keepZSetup);
    }

    int fieldCount() const override { return gcode::kSurfacingFieldCount; }

    Field field(int i) const override {
        const gcode::SurfacingFieldInfo &f = gcode::surfacingField((SurfacingField)i);
        return Field{f.name, f.label, f.fieldUnit, f.advanced, f.defaultText};
    }

    // The library's own message for a value below the field's minimum: its limits in its words
    // ("Between 1 and 3000 mm", "Between 0 and the width")
    const char *limitsText(int i) const override {
        SurfacingParams p;
        const gcode::SurfacingFieldInfo &f = gcode::surfacingField((SurfacingField)i);
        gcode::setSurfacingValue(p, (SurfacingField)i, f.min - 1);
        const char *messages[gcode::kSurfacingFieldCount] = {};
        gcode::surfacingErrors(p, messages);
        return messages[i] ? messages[i] : "";
    }

    int switchCount() const override { return 1; }

    // "Probe the surface for Z zero": off, Probe X and Probe Y are unused (15 §23)
    Switch switchInfo(int) const override {
        return Switch{"probe", gcode::surfacingForm().probeLabel, SurfacingParams().probe,
                      (1u << (int)SurfacingField::ProbeX) | (1u << (int)SurfacingField::ProbeY)};
    }

    uint32_t messages(const Text *texts, const bool *switches, const char **out) const override {
        SurfacingParams p = params(texts, switches);
        return gcode::surfacingErrors(p, out);
    }

    bool plan(const Text *texts, const bool *switches, char *summary, size_t summaryLen, char *name,
              size_t nameLen) const override {
        gcode::SurfacingPlan plan;
        if (gcode::planSurfacing(params(texts, switches), plan) != gcode::Status::Ok) return false;
        snprintf(summary, summaryLen, "%s", plan.summary);
        snprintf(name, nameLen, "%s", plan.name);
        return true;
    }

    gcode::Status write(const Text *texts, const bool *switches, gcode::ByteWriter &writer,
                        gcode::Arena arena) const override {
        gcode::SurfacingPlan plan;
        return gcode::writeSurfacingJob(params(texts, switches), writer, arena, plan);
    }

    size_t writeArena() const override { return gcode::kSurfacingBufferSize; }

private:
    static SurfacingParams params(const Text *texts, const bool *switches) {
        SurfacingParams p;
        for (int i = 0; i < gcode::kSurfacingFieldCount; i++) {
            gcode::setSurfacingValue(p, (SurfacingField)i, gcode::fieldValue(texts[i], strlen(texts[i])));
        }
        p.probe = switches[0];
        return p;
    }
};

const Surfacing surfacing;
const Generator *const list[] = {&surfacing};

}  // namespace

int count() { return (int)(sizeof(list) / sizeof(list[0])); }
const Generator &at(int i) { return *list[i >= 0 && i < count() ? i : 0]; }

int find(const char *id) {
    for (int i = 0; i < count(); i++) {
        if (strcmp(list[i]->id(), id) == 0) return i;
    }
    return -1;
}

}  // namespace Generators
