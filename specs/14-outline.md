# 14 — Outline check (M7)

The outline of the cut on the Job screen, and a generated file that runs the bit around it with
Z raised, from the G-code library's C3 phase (CNC-Tools spec 13, port 15 §18). Milestone M7
([08](08-milestones.md)); decisions D10, D77, D110, D111. The screen is
[03 §3](03-screens.md#3-job), Run is [03 §4](03-screens.md#4-run); the strip is M6's
([13 §1](13-transforms.md#1-on-the-job-screen-d109)).

What the outline is, what blocks it, what it warns about and the file's every byte are the
library's (CNC-Tools 13 §1 to §4). The display builds it in every preview analysis already
(D77): the Outline view is immediate, and Run outline writes about 12 KB without reading the
job again. The job's own file is never changed (G7).

## 1. The Outline view (D110)

Outline is the sixth place of the strip (728, 220 on screen), a toggle: lit while on.

```
+--------------------------------------------------------------------------------+
| Spoilboard_DogHoles.gcode    789 KB    Controller SD  /jobs           [Change] |
| Rotated: uploads as Spoilboard_DogHoles.r90.gcode                              |
|--------------------------------------------------------------------------------|
|                                                   [Fit] | [Rot L ] [Rot R ]    |
|      the job dimmed, the outline bright over it         | [Flip H] [Flip V]    |
|                                                         | [ Undo ] [Outline]*  |
|--------------------------------------------------------------------------------|
| 864 x 520 mm  Z -19..15  T2  90 ops  ~2h10                +-----------------+  |
| 1 outline, 12 points, within 1 mm · X-3.8–46.2 Y2–30 mm   | Run outline   > |  |
+--------------------------------------------------------------------------------+
```

| Item | Behaviour |
|------|-----------|
| Outline on | The preview draws the job **dimmed** (its colours 72% of the way toward the background), the stock box, job zero and the probe point as before, and over them the outline's loops (`outlineLoops()`) as closed lines, 2 px, in yellow; a loop of one corner (a lone hole) as a dot. Fit, double tap and drag as before. The trace's start point isn't marked: the library gives it only in the file (`OutlineResult` has no start); for most jobs it is job zero, which the cross shows |
| Warnings line | The outline's summary (`OutlineResult::summary`) first, then the preview's own warnings (11 §5). A transform's summary (13 §1) comes back when Outline is off |
| Use this job | Becomes **Run outline** (§2) |
| Transforms | Still work: the new step's analysis brings its own outline, and the view stays on. Undo the same |
| Off | Another tap, or another file chosen. Leaving the Job tab keeps it |

**When Outline works:** as the transforms (13 §1): the preview is READY and nothing else runs
on the worker task; greyed out with the reason when tapped. It works during a job (only Run
outline is greyed out then, S3) and with no controller. Without an outline:

| Why | Tapped |
|-----|--------|
| The report blocks (B-G10, B-G92, B-UNITS, B-WCS, B-LINE-TOO-LONG) | The blocked list as 13 §3, titled "Can't make an outline check"; the view doesn't change |
| No cutting moves (`OutlineResult::empty`) | Notice "No cutting moves found." |
| `outlineStatus` OutOfMemory | Notice "No outline: the job is too large for the outline's memory." (02 §6) |
| Cancelled or another status | Notice with the status's text |

**Warnings** (W-ARC-LINE, W-UNKNOWN-POS, W-CANNED, W-COMP, W-AXIS, W-SYNTAX): the first tap
shows them as 13 §3's confirm, titled "Outline check: please confirm", under "The outline may
not match the cut:", with Cancel and **Show outline**. Confirmed once per chosen job, as the
transforms' (D108): a step with no new rule doesn't ask again. The outline's rules are
remembered apart from the transforms'.

## 2. Run outline (D110, D111)

1. **Write** the file (`writeOutline()`, on the worker task) to `/lrt/work/outline.gcode`,
   with the job's net name (13 §4; the original's name without steps) as `sourceName` for the
   header comment. A bar while it writes is not needed (about 12 KB); a failure shows the
   status's text and leaves Job as it was.
2. **Upload** it to `/sd/fluidtouch/uploads/` (D53) as the library's name for it
   (`outlineCheckName()` of the net name: `Spoilboard_DogHoles.r90.outline.gcode`), with
   Use this job's progress bar and Cancel. A file of that name is **replaced without asking**:
   it is always made fresh from the job. It counts once the controller lists it at its size
   (S6).
3. **Run's start panel for the outline**, marked as an outline check (§3). The chosen job
   doesn't change: Job still shows it, with its steps.

The outline file is never offered as a job of its own: the picker's uploads folder lists it
like any file, and choosing it there makes it an ordinary job.

## 3. On Run

**Start panel.** An "Outline check" banner over the preview, the file's name, and over START:
"No Z moves: raise the bit clear of the work and the clamps first." START opens a confirm,
"Is the bit raised?", with Cancel (the default) and **Start outline**; only then is
`$SD/Run` sent. The display moves nothing itself (D111).

**Running.** The banner stays. The panel as for a job without the feed override (rapids run
at the machine's rate; the override doesn't apply) and without "op N of M". Time left is
D51's, from the controller's percent. PAUSE and ABORT (the status bar's STOP) as for a job.
The preview is Job's Outline view (the chosen job dimmed, the outline bright) with the tool
marker at the work position (11 §6); no cut-so-far layer, and Run doesn't follow the job's
lines (the file running isn't the job, 11 §6's match fails by name).

**Finished or aborted.** The result as for a job ("Outline done" / the abort reason), and three
buttons:

| Button | Does |
|--------|------|
| **Use this job** (play colour) | The chosen job's Use this job (03 §3, 13 §5) from here: the upload with its bar and Cancel, the replace confirm and a failure shown on Run's panel; then Run's start panel for the job. No trip to the Job tab |
| Run outline again | Back to the outline's start panel (the file is still on the controller) |
| Back to Job | To the Job tab; Run is back on the outline's start panel, as Run again leaves a job |

## 4. Services

**PreviewService** keeps the last successful analysis's outline (the `Analysis` it copies:
`outlineStatus`, `outline`, `outlineHeld`, `arenaUsed`, `arenaPeak`), valid while the preview
is READY and the arena isn't lent past `outlineHeld` (a transform's arena already stops below
it, 13 §7). It gains:

| Call | Does |
|------|------|
| `outlineStatus()` | Ok, Blocked, or why there is no outline |
| `outlineReport(report)` | The report for §1's dialogs (`outlineReport()`) |
| `outlineLoops(result)` | The loops and summary for the view (`outlineLoops()`) |
| `writeOutline(path, name)` | §2 step 1, on the worker task; READY and idle only |

**OutlineService** (`src/services/outline_service.*`): §1's toggle and confirmed rules, and
§2: the write, then `FileService::upload(path, true, remoteName)`, then
`JobService::readyOutline(path, name, size)`. `clear()` when another job is chosen.

**JobService** gains the outline run: `readyOutline()` sets Run's job to the outline file with
`runIsOutline()` true; Run's job and the chosen job are already apart, so the chosen job is
untouched. `again()` keeps the outline; the end panel's Use this job calls `use()`, whose
`PREP_*` states Run's panel shows.

**RunPreview** draws the outline over the dimmed job while `runIsOutline()`.

## 5. Memory

- The outline is held at the arena's top (`outlineHeld`: the reference job's few KB, 06) while
  the job is chosen; the view reads it, nothing is copied.
- `writeOutline()` takes its 4 KB buffer from the arena between the analysis and the outline;
  the file goes through the SD writer's 16 KB (13 §6).
- Nothing else: no new canvas, no grid (the grid was the analysis's, given back).

## 6. Testing

- **Library:** the device suite's `outline` group passes on the display (06): passed with
  0.3.0 and since.
- **Output equal to the editor's:** Run outline's file for each reference job against its
  release `outline.tsv` (SHA-256, length, loops, points, summary), with the case's name as the
  job's name (the name is in the header comment); and for a rotated job, against the editor's
  outline of the editor's rotated file.
- **Simulator:** the view on the escape wheel and the reference job (the loops on the cut, the
  start ring, the summary on the warnings line, Run outline in place of Use this job); a
  transform with Outline on; the blocked list (`synthetic-outline-blocking`); the warnings
  confirm once per job (`synthetic-outline-warnings`); no cutting moves
  (`synthetic-outline-no-cut`); Run outline uploading under its name and replacing it the
  second time (a fake FluidNC with HTTP on port 80); the start panel's confirm; the run with
  its banner, no feed override; the finished panel's three buttons, Use this job uploading the
  real job from Run.
- **On the device:** the outline of a real job run with the bit raised: it goes around where
  the job will cut, starts and ends at the job's start, and Use this job then runs the job.

## 7. State (2026-11-30)

Built on `lrt/m7-outline`: PreviewService keeps the analysis's outline (`outlineStatus()`,
`outlineReport()`, `outlineLoops()`, `writeOutline()`), `OutlineService`, the canvas's Outline
view, Job's Outline button, report dialog and Run outline, Run's outline check (the confirm,
the panel, the end's Use this job with its upload and replace confirm). The firmware builds;
**nothing is run on the device yet.**

Checked in the simulator (the fake FluidNC with HTTP on port 80 serving a scratch folder):

- Run outline's file for `reference-CNC_EscapeWheel.gcode` (4,842 bytes) and
  `reference-Spoilboard_DogHoles.gcode` (11,876 bytes, 45 loops): SHA-256 and length equal
  the release's `outline.tsv`, byte for byte; `synthetic-outline-warnings` equal too (with the
  case's name in the header for the `.nc` name the picker needs).
- The escape wheel rotated with Outline on: the view stays on with the step's outline, the
  upload is `reference-CNC_EscapeWheel.r90.outline.gcode`, and the file equals the library's
  standalone `outlineCheck()` of the same step file (host build).
- The view (dimmed job, loops, summary on the warnings line, Run outline in place of Use this
  job); `synthetic-outline-blocking` (B-G10, B-G92, B-UNITS, B-WCS with their line texts);
  `synthetic-outline-no-cut` ("No cutting moves found."); `synthetic-outline-warnings` (five
  warnings, Show outline, not asked again after Outline off and on).
- The upload replacing nothing on a fresh card; Run's start panel with the warning, the
  confirm, the run ("Outline check" on the panel, no feed override, the outline view with the
  marker), "Outline done", Use this job uploading the escape wheel from Run and opening its
  start panel.

Checked in the simulator on 2026-12-01 (the escape wheel, `CNC_EscapeWheel.gcode`, the fake at
20x speed):

- **A Controller SD job's outline:** chosen from `/jobs` on the fake's card, downloaded and
  analysed, Outline on, Run outline uploads `CNC_EscapeWheel.outline.gcode` (4,832 bytes),
  the confirm, the run, "Outline done"; Use this job then opens the job's start panel at once
  (a Controller SD job needs no upload).
- **Replacing the outline file:** Run outline with the file already there, from Job and again
  after "Run outline again": uploaded over it each time, no dialog.
- **The replace confirm on Run:** a Display SD job already uploaded once; after its outline,
  Use this job on Run's end panel asks "CNC_EscapeWheel.gcode is already on the controller, in
  /fluidtouch/uploads/. Replace it?"; Cancel returns to the end panel, Replace uploads and opens
  the job's start panel.
- **Cancel during an upload** (the fake's HTTP at 1 KB/s): found that a Cancel after the last
  byte was sent didn't take: the upload finished unfollowed and Run outline stayed greyed out.
  Fixed (D112). Then, on Job: Cancel hides the bar, the upload ends as cancelled, and Run
  outline works again; on Run's end panel: Cancel during Use this job's upload returns to the
  three buttons, and Use this job again asks to replace and goes on to the job's start panel.

**On the device (2026-12-03, Jeffrey): all good.** The Outline view on a real job, Run outline
with the "Is the bit raised?" confirm and the trace around the cut, the run's panel (no feed
override, the marker following, PAUSE and ABORT), "Outline done" with Use this job running the
job, Run outline again and Back to Job, and Cancel during an upload (Run outline available
again at once, D112).
