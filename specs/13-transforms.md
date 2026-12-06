# 13 — Transforms (M6)

Rotate 90° and Flip on the Job screen, from the G-code library's C2 phase (CNC-Tools specs 06
and 12, port 15 §5.3). Milestone M6 ([08](08-milestones.md)); decisions D70, D76, D108, D109.
The screen is [03 §3](03-screens.md#3-job); the preview it redraws is [11](11-preview.md).

What a transform does to a file, what blocks it and what it warns about are the library's
(CNC-Tools 06 §5, 12 §3): the display collects the tap, shows the report, and keeps the
files. It never changes G-code itself (04 §4), and the original file is never modified (G7).

## 1. On the Job screen (D109)

The four transforms and Undo sit in a strip right of the preview, two columns of three
buttons; the sixth place is Outline's (M7). The preview narrows to 640 x 204 and keeps its
height, which suits the LowRider's tall jobs.

```
+--------------------------------------------------------------------------------+
| Spoilboard_DogHoles.gcode    789 KB    Controller SD  /jobs           [Change] |
| Rotated: uploads as Spoilboard_DogHoles.r90.gcode                              |
|--------------------------------------------------------------------------------|
|                                                   [Fit] | [Rot L ] [Rot R ]    |
|                   preview  640 x 204                    | [Flip H] [Flip V]    |
|                                                         | [ Undo ] [Outline]   |
|--------------------------------------------------------------------------------|
| 864 x 520 mm  Z -19..15  T2  90 ops  ~2h10                +-----------------+  |
| Rotated 90° CW · 14,180 of 14,189 lines changed · ext...  | Use this job  > |  |
+--------------------------------------------------------------------------------+
```

| Control | Behaviour |
|---------|-----------|
| Rot L / Rot R | Rotate 90° CCW / CW (`TransformKind::RotateCCW`, `RotateCW`), §2 |
| Flip H / Flip V | Mirror X / Y (`FlipH`, `FlipV`), "Flip only" after the W-FLIP confirm (§3, D70) |
| Undo | Back one step (§4). Greyed out with no step to go back to (none, or at the oldest kept after a 9th) |
| Outline (M7) | The Outline view ([14 §1](14-outline.md#1-the-outline-view-d110)) |
| File line | The chosen (original) file, as in M5. With steps, its second line names what Use this job uploads: "Rotated: uploads as `name.r90.gcode`" (§4) |
| Info line | The current step's analysis, as for any job (11 §5) |
| Warnings line | The last step's summary from the library (`TransformResult::summary`), kept until the next transform or Undo; after Undo, the then-current step's own summary, or nothing at the original. The preview's own warnings follow it (D108) |

**When the buttons work:** the preview is READY (a job chosen and analysed) and nothing else
runs on the worker task. Greyed out, with the reason in the status bar when tapped (D38):
"Not while a job runs." (S3), "Wait for the preview." (fetching or analysing), "No preview
without the display SD." (D82). A transform needs no controller: it works offline.

## 2. Running a transform

A tap runs, on the worker task (02 §7):

1. **Check** (`check()` keeping its state for `applyChecked()`, 15 §5.3) on the current
   step's file. Then, by the report:
   - **Blocked**: the blocked list (§3.1). Nothing changes.
   - **Warnings**: the confirm (§3.2), unless every warning rule in it was confirmed before
     for this job (D108). Cancel: nothing changes.
   - **W-FLIP** (a flip): the Flip confirm (§3.3), on every flip. Cancel: nothing changes.
   - Neither: straight on.
2. **Apply** (`applyChecked()`, `FlipChoice::FlipOnly`) into a new step file (§4), through
   the SD writer. `FileChanged` (the guard) or any failure deletes the partial file and
   shows the reason; nothing changes. `linesChanged` 0: the file is deleted and the warnings
   line says "No changes"; no step is made (CNC-Tools 05 §4).
3. **Analysis** of the new file for the preview, with the outline, as for any job (D75,
   D77). The step is then the current one.

**Progress (D76):** the preview area shows the transform's name ("Rotating 90° CW…"), one
bar over the five passes (check 2, apply 1, analysis 2) and Cancel, as the analysis does
(11 §2). While a confirm or the blocked list is shown, nothing runs.

**Cancel** during the check or the apply: the partial file is deleted and the preview of the
current step comes back at once (its segments are untouched until the analysis starts).
During the analysis of the result: the step is dropped and the step before it is analysed
again, as Undo does.

**Expected times on the device** (06, C2, with `applyChecked()`): about 3 s for the escape
wheel (157 KB), 17 s for the reference job (789 KB), 1½ min for 5 MB, plus the result's
analysis (11 §2): 1.6 s, 7.7 s and 37 s. No size limit beyond D66's 10 MB. Seen on the
device (2026-11-29): the reference job's rotation took about 17 s from the tap to the new
preview, analysis included, under one bar.

## 3. The dialogs

Over the screen's content (800 x 360); the status bar stays visible. Their titles and the
sentence under them follow the editor's (CNC-Tools 07 §4); every reason is the library's
text, unchanged (`Issue::reason`).

### 3.1 Blocked

```
+--------------------------------------------------------------------------------+
| Can't rotate this file                                                         |
| Rotate 90° CW was not applied. The file contains G-code that can't be rotated  |
| safely:                                                                        |
|--------------------------------------------------------------------------------|
| Line   Code                     Reason                                         |
| 12     G92 X0 Y0                Coordinate offset (G92) ...                    |
| 845    G53 G0 X-5 Y-5           Machine-coordinate XY move ...                 |
| ...                                       (scrolls; "and 37 more…" at the end) |
|--------------------------------------------------------------------------------|
|                                                                      [Close]   |
+--------------------------------------------------------------------------------+
```

- Every issue of the report, blocking first, then warnings (the library's order, at most
  200, then "and N more…" from `Report::omitted`).
- **Code** is the line's text, read from the file at the issue's offset (`Issue::offset`,
  `length`; one seek each, not the library's `reportLineText()`, which reads from the
  start), cut to fit with "…".
- "Can't flip this file" / "Flip horizontally was not applied" for a flip.

### 3.2 Warnings

The same list, titled "Rotate 90° CW: please confirm", under "The result is right only if
these assumptions hold:", warnings only, with **Cancel** (the default) and **Continue**. Continue records the report's warning rules (`Issue::ruleId`,
such as `W2`) for this job: a later transform whose warnings are all recorded doesn't ask.
A new rule, or a report past its 200-issue cap, asks again. The record is cleared when
another file is chosen (CNC-Tools 05 §4, its D46; kept through Undo).

### 3.3 Flip

Titled "Flip horizontally: please confirm", under "Flipping changes how the bit meets the
material:", W-FLIP's reason (climb and conventional cuts swap) with **Cancel** and **Flip only**; other
warnings in the same report are listed under it and confirmed with it. "Flip and reverse cuts",
the editor's recommended choice, needs CNC-Tools' C4 port and is potential future work (D70,
D123, [15 §1](15-future.md#1-flip-and-reverse-cuts-taken-out-of-m9-d123)). Asked on
every flip, as in the editor.

## 4. Steps, Undo and the name (D108)

- Each transform's output is a **step**: a file `/lrt/work/steps/<n>.gcode`, from 1. The
  original (a display SD file where it is, or a Controller SD file's copy in `/lrt/work/`)
  is step 0 and is never written. Clearing the working folder for a new job (02 §5) clears
  `steps/` too.
- **Undo** deletes the last step's file and analyses the step before it again (seconds for a
  large job: 11 §2). Undo goes back to the original; there is no Redo (doing it again is
  one tap).
- **At most 8 steps.** A 9th deletes the oldest step's file; Undo then stops at the oldest
  one kept.
- **The net result.** The steps together are one of the eight placements of the job, kept as
  a rotation (0, 90, 180 or 270° CW) and whether it is mirrored. It names the upload:

  | Net result | Name | For example |
  |------------|------|-------------|
  | None | The original's own name; no upload needed for a Controller SD file | Rot R then Rot L; Flip H twice; Rot R four times |
  | Rotated 90° CW | `.r90` | Rot R; Rot L three times |
  | Rotated 180° | `.r180` | Rot R twice; Flip H then Flip V |
  | Rotated 270° CW (90° CCW) | `.r270` | Rot L |
  | Mirrored in X | `.fh` | Flip H; Flip V then Rot R twice |
  | Mirrored in Y | `.fv` | Flip V |
  | Rotated 90° CW, then mirrored in X | `.r90.fh` | Rot R then Flip H; Flip V then Rot R |
  | Rotated 90° CW, then mirrored in Y | `.r90.fv` | Rot R then Flip V; Flip H then Rot R |

  The suffix goes before the extension: `Spoilboard_DogHoles.r90.gcode`, `part.fh.nc`.
- **A step that brings the net back to none** returns to the original itself, as if every
  step were undone (no transform runs, the steps are cleared, the original is analysed again,
  and the warnings line says "Back to the original file."): two rotations that cancel give the
  same toolpath but not the same bytes, since coordinates are rounded on the way.
- Undone and dropped steps' files are not deleted at once: a slot is written over when it is
  used again, and the folder is cleared with the working folder. Nothing deletes files from
  the main loop while the worker task may be reading the card.
- The steps are the chosen job's: choosing another file drops them.

## 5. Use this job

With steps, Use this job uploads the current step's file to `/sd/fluidtouch/uploads/` (D53)
under the net name (§4), with the overwrite confirm if that name is there, and offers it to
run once the controller lists it at its size (S6); then Run's start panel, as for a display
SD file. Without steps, as in M5. Run follows the uploaded file: its preview is the current
step's analysis (11 §6), not the original's.

## 6. Services

**`TransformService`** (`src/services/transform_service.*`): the steps, the net result, the
confirmed warning rules, and the work of §2 on the worker task, one at a time with the
fetch, analysis and upload (02 §7).

| Call | Does |
|------|------|
| `canTransform()`, `busyReason()` | §1's rule |
| `start(kind)` | §2 step 1 on the worker task |
| `state()` | Idle, Checking, Blocked, Confirm, Applying, Analysing, Failed |
| `report()`, `lineText(i)` | The report for §3, and each issue's line text |
| `proceed()`, `discard()` | The answer to a confirm |
| `undo()`, `stepCount()`, `netName(out)`, `summary()` | §4 |
| `cancel()` | §2's Cancel |
| `clear()` | A new job is chosen |

**PreviewService** gains `loadStep(path)`: analyse this file for the chosen job (keeping the
job's name, card and source), as `load()` does for a display SD file. **JobService::use()**
uploads the current step under the net name when there are steps.

**The SD writer** (`src/services/sd_writer.*`): the library's `ByteWriter` onto a display SD
file with a 16 KB buffer, taken from the device suite's (and used by M8's generators).

## 7. Memory

- The check and the apply use the preview's 512 KB arena (D77) **below the outline's held
  bytes** (`Analysis::outlineHeld`, at the arena's top), so the current step's outline stays
  for M7 until the result's analysis replaces it. The reference job's check and apply take
  140 KB (06), the 5 MB fixture 74 KB.
- `check()`'s state stays in the arena while a confirm waits; nothing else uses the arena
  then. A new file chosen meanwhile discards it.
- The Job canvas is 640 x 204, 255 KB (was 784 x 204, 313 KB).
- The steps take room on the display SD only: at most 8 files the size of the job.

## 8. Testing

- **Library:** the release's device suite `transform` group passes on the display (06): every
  golden case's report and output, byte for byte against the editor's.
- **Simulator:** each transform on the escape wheel and the reference job, the preview and
  info line redrawn; the warnings line's summary; a blocked file (`classification-g92.nc`)
  with its list and line texts; a warnings file (`classification-w2-units-assumed.nc`)
  confirmed once, then not asked again until another file is chosen; Flip's confirm each
  time; Cancel in each phase; Undo to the original; the 9th step; every row of §4's table by
  its example taps, with the name on the file line; Rot R then Rot L back to the original;
  Use this job uploading under the net name (fake FluidNC); greyed out during a job and while
  the preview loads.
- **Output equal to the editor's:** each single transform of the reference job, and Rot R then
  Flip H, against the G-code Editor's saved output for the same steps (host compare of the
  files from the simulator's display SD folder).
- **On the device:** the reference job rotated within the expected time (§2); a rotated job
  uploaded, run with the bit raised (Z offset) or cut, matching its preview.

## 9. State (2026-11-30)

Built on `lrt/m6-transforms`: `TransformService`, `SdWriter`, PreviewService's `loadStep()`,
`loadCopy()` and the lent arena, `FileService::upload()` with a remote name, Job's strip,
progress and report dialog.

**On the device (2026-11-29, Jeffrey, 79fd7ed):** the reference job's Rot R in about 17 s
in all; Cancel during the bar; a warning asked once per job; Flip's confirm, Cancel leaving
the job as it was; Rot R then Flip H as `.r90.fh` and Undo twice to the original, then
greyed out; Rot R then Rot L back to the original; a Controller SD job transformed and undone
without a download; Use this job with a rotated job (uploaded under the net name, run, Run's
preview following it: CenterWheel rotated, 82.8 min); the buttons greyed out during a job.
The blocked list was not tried on the device (it was in the simulator).

Found there and fixed (simulator checked, device not yet):

- **A stray character after "90" in the progress title:** the title's "°" (and the blocked
  list's "and N more…") had been written double-encoded into `screen_job.cpp`. Now escapes.
- **The bar went back once during the check:** `check()` rewinds before its first pass, so
  `SdReader::passes()` was 2 from the start and the second pass drew from 20% again. A rewind
  before any line is read no longer counts as a pass. The step file is unchanged (the escape
  wheel's Rot R still equals `transforms.tsv`).

Checked in the simulator (with the fake FluidNC):

- Each of Rot R, Rot L, Flip H, Flip V on `reference-CNC_EscapeWheel.gcode`, and Rot R on
  `reference-Spoilboard_DogHoles.gcode`: the step file's SHA-256 and length equal the
  release's `transforms.tsv` (the editor's output), byte for byte.
- The blocked list (`classification-g92.nc`, B-G92 with its line text); the warnings confirm
  (`classification-w2-units-assumed.nc`), asked once, then not again for that job; "No
  changes" for a file whose lines don't change; the reference job's W5 confirm, Cancel
  then asked again; Flip's confirm with "Flip only".
- Rot R then Flip H named `.r90.fh` ("Rotated and flipped"); Undo twice to the original;
  Rot R then Rot L back to the original without a transform; nine steps (RRRLRLRLR): the 9th
  in the oldest's slot, Undo down to the oldest kept (`.r180`), then greyed out.
- A Controller SD job: transformed from the working folder's copy, Undo back to that copy
  with no download.

Not checked yet: a chained result against the editor's own output (Rot R then Flip H), and
every row of §4's table by its taps (the composition was checked by hand and in a script: all
eight results and the table's examples).
