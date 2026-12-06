# 15 — Potential future work

Things that were considered and put aside, with what is known about them, so they can be
picked up later without starting again. Nothing here is scheduled; each item gets a milestone
(08) only when Jeffrey asks for it.

## 1. Flip and reverse cuts (taken out of M9, D123)

**What it is.** Flipping a job mirrors it, which turns climb cuts into conventional cuts and
the other way round (W-FLIP). The G-code Editor offers a second choice, "Flip and reverse
cuts" (its recommended one): after mirroring, each closed profile whose reversal is provably
the same cut is run backwards, so the cutting direction is what it was. Ramps, moves between
passes and anything not provably safe stay mirrored, and the summary says how much was
reversed ("cuts reversed: 2,406 of 2,732 cutting moves"). The rules are CNC-Tools'
`gcode-editor/specs/12-op-flip.md` §3.1.

**Where it stands (2026-12-06).**

- The editor's TypeScript version exists: `packages/core/src/ops/reverse-cuts.ts` (257 lines)
  with `packages/core/test/reverse-cuts.test.ts`.
- The C++ library has the choice in its interface (`FlipChoice::FlipAndReverseCuts`) but
  returns `NotSupported` for it. The port is phase **C4** of CNC-Tools spec 15, "Not
  scheduled".
- The display offers "Flip only" with the W-FLIP warning confirmed (D70; 13 §3.3), which is
  how M6 shipped.

**What it would take.**

1. **In CNC-Tools:** schedule C4 in its spec 15. Port `reverse-cuts.ts` to the C++ core with
   its tests and golden cases (byte-identical to the editor's output). Release it (0.8.0 or
   later) through its usual pull request and promote steps.
2. **Here:** take the release with `tools/gcode_core.py` (D69). The flip dialog (13 §3.3)
   gains "Flip and reverse cuts" as the recommended button beside Cancel and "Flip only", and
   the info line shows the library's summary. The device suite's `transform` group covers the
   new golden cases. Check it in the simulator, then on the device.
3. **On the device:** flip and reverse a real job, and time it on the largest one (the
   Spoilboard job): reversing adds a pass over the file.

**Why it was put aside.** Flip is rarely used on this machine, and "Flip only" with the
warning is enough for now (2026-12-06, Jeffrey).

## 2. Other items not scheduled

| Item | Where it is described | State |
|------|-----------------------|-------|
| Move (shift the job in X and Y) | D70; 03 §3 | Waits until it is a G-code Editor feature with a device contract |
| Travel X/Y/Z settings | 03 §6 | Comes with the Move screen, the first thing to use them |
| The display flickering, most during a OneDrive download | Q28 | Left for later; Q28 lists what to try, in order |
| "Save to CNC inbox" in the G-code Editor | D120; 05 §6 | Belongs to CNC-Tools; handed over there (2026-12-06) |
