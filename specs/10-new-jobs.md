# 10 — New jobs (generators)

A **generator** makes a complete job from a few values, with no file to start from. The first
is the G-code Editor's New Surfacing Job (CNC-Tools spec 14; its port, CNC-Tools 15 §20). This
spec is how the display offers generators, so that more can be added later with little work:
one form, one flow and one service for all of them, and per generator only what its library
release provides. Milestone M8 ([08](08-milestones.md)); decisions D78, D107, D114. Written for
library 0.7.0 (CNC-Tools 15 §20, with §22's probe location and §23's keeping Z zero).

## 1. What a generator is on the display

| Part | Where it comes from |
|------|---------------------|
| Title ("New Surfacing Job"), a one-line description, the set-up line (where to zero), the bit line (what to fit), the advanced group's title | The library, as finished text (`surfacingForm()`, CNC-Tools 15 §20.4, revision 16), and the tool's data (`surfacingBit()`) |
| Fields: label, unit as shown, main or advanced group, limits, default text | The library (`surfacingField()`, CNC-Tools 15 §20.4): for surfacing, nine |
| Switches (an on/off choice, not a number): label, default, the set-up text for each state | The library: Surfacing's one, "Probe the surface for Z zero" (`probeLabel`, `SurfacingParams::probe`, on), with `probeSetup` or `keepZSetup` after the set-up line (CNC-Tools 15 §23, its D74) |
| Which fields a switch turns off | The adapter (§7), from the library's spec: off, Surfacing's switch turns off Probe X and Probe Y, which then have no message (15 §23) |
| A field's text to its value; each field's message | The library (`fieldValue()`, the rule for every generator's number fields, CNC-Tools D70; `surfacingErrors()`) |
| The summary line and the file name, as the values are typed | The library (`planSurfacing()`) |
| The file | The library (`writeSurfacingJob()`), into the display's working folder |
| The form, the keypad, the flow, where the values are kept | The display, the same for every generator (§3 to §6) |

The display holds no G-code knowledge of its own about a generator: no limits, no labels, no
texts that the editor also shows. What the editor's dialog shows, the display shows from the
same data, so the two can't drift ([04 §4](04-gcode-library.md#4-new-features-from-the-editor)).

## 2. Adding a generator later

1. The generator is specified in CNC-Tools with a Device section (its §12.3 contract) and
   ported; its release lists it in the manifest's `features` (CNC-Tools 15 §9.5).
2. Here: the release is integrated as any other (04 §1) and its device suite group passes.
3. One **adapter** is added to the generator list (`src/services/generators.*`, §7): about 50
   lines that map the generator's typed library calls onto the common interface. Nothing else
   changes: it appears under New job in the picker, with its own form built from its data.

What the common interface needs from every generator is the list in §1. CNC-Tools 15 §12.6
(revision 16) makes it the shape every generator provides, Surfacing's, and adds a shared
descriptor, `gcode/generators.h`, with the second generator. From that release the adapters
are replaced by one generic adapter over the descriptor, and a release that adds a generator
needs no code here at all.

Fields are numbers today, and a generator may have switches (§1), drawn as checkboxes. A
choice field (a bit from a list, a direction) comes as field data
from the library when a generator first needs one (15 §12.6: its options with ids and labels,
its default, its message); the form then draws a list where it draws a number field. It is not
built now.

## 3. Where it starts: New job in the picker

The Job file picker ([03 §3](03-screens.md#file-picker)) gets a third card beside Controller SD
and Display SD:

```
+--------------------------------------------------------------------------------+
| [Controller SD] [Display SD] [New job]                                [Close]  |
|--------------------------------------------------------------------------------|
| Surfacing                                                                      |
| Skims the area in one pass with an inward clockwise spiral, so the cut is      |
| conventional.                                                                  |
| ...                                              (one row per generator)       |
+--------------------------------------------------------------------------------+
```

- One row per generator: its title ("New Surfacing Job") and its description (up to two lines),
  both from the library. A tap opens its form (§4) over the picker.
- The picker reopens on what was used last: New job, or an SD card and its folder (D114).
- **Greyed out while a job runs or is held** (S3: making a job is a file action), with the
  reason under the card: "Not while a job runs."
- No display SD card: the rows are greyed out with "A new job is written to the display SD
  first. Insert a card." (the job is written there, §5).

## 4. The form

Opens over the screen's content (800 x 360); the status bar stays visible.

```
+--------------------------------------------------------------------------------+
| New Surfacing Job                                                      [Close] |
| Bit: 1/2in 14° dovetail (Freud 22-104), 12.7 mm at the tip                     |
| Zero X/Y at the area's lower-left corner; the bit hangs 6.35 mm past every edge.|
| Probe on a high spot, measured from that corner.                               |
|--------------------------------------------------------------------------------|
| Width (X) [ 300      ] mm    Height (Y) [ 200      ] mm   Depth [ 0.1    ] mm  |
|                                                                                |
| [x] Probe the surface for Z zero   Probe X [ 10    ] mm   Probe Y [ 250   ] mm |
|                                                        Between 0 and the height|
| > Stepover and feeds                                                           |
|--------------------------------------------------------------------------------|
| Fix the values marked in red.                                                  |
|                                                   [Defaults]    [ Create > ]   |
+--------------------------------------------------------------------------------+
```

The fold opened, scrolled to its end (the title and Close stay; the lines above the first rule
scroll with the fields; the summary and the buttons stay). Scrolling is accepted for now (D114):
with the keep-Z set-up text (three lines) the fold's title is below the visible part:

```
|--------------------------------------------------------------------------------|
| [x] Probe the surface for Z zero   Probe X [ 10    ] mm   Probe Y [ 10    ] mm |
|                                                                                |
| v Stepover and feeds                                                           |
| Stepover [ 40 ] % of bit  Feed [ 1200 ] mm/min  Plunge [ 300 ] mm/min          |
|                                                                                |
| Spindle  [ 18000 ] rpm                                                         |
|--------------------------------------------------------------------------------|
| 300 × 200 mm at 0.1 mm · 21 laps, 12.5 m of cutting, about 10 min              |
|                                                   [Defaults]    [ Create > ]   |
```

| Element | Behaviour |
|---------|-----------|
| Title, bit line, set-up line | From the library (`surfacingForm()`). The bit line names what to fit before the job's first prompt. The set-up text is `setup`, then `probeSetup` with the probe switch on or `keepZSetup` with it off (up to three lines) |
| Switch | A checkbox with its label, before the fields it turns off (Surfacing's before Probe X, 15 §23). It opens at its default every time (§6). Off, its fields are greyed out: still shown with their texts, not editable, no message. Changing it re-checks the fields and the summary |
| Fields | 40 px tall, smaller than Settings' 48 (D114: to see how it feels on the device). In the library's order, each with its text as typed, its label before and its unit after: the main group (Width, Height, Depth; then the switch, Probe X, Probe Y), then the advanced group in a **fold** titled from the library ("Stepover and feeds"), **closed** when the form opens, as in the editor (D107). Opening it makes the form's middle scroll; the summary and the buttons stay at the bottom |
| A closed fold with a message | Its title in red with the count: "Stepover and feeds · 1 value marked in red". A tap opens it |
| Editing a field | A tap opens the **text keypad** (§4.1) with the field's text |
| Message | Under its field in red, from the library (`Enter a number`, `Between 1 and 3000 mm`, `Between 0 and the width`). Every field is checked again whenever any field or the switch changes: a probe field's message depends on the width (height) (15 §22) |
| Summary | The library's summary for the current values, recomputed when a field changes; "Fix the values marked in red." while any field has a message |
| Defaults | Puts every field back to its default text and every switch to its default (the probe on). No confirm: the kept values (§6) change only on Create |
| Create | Greyed out while any field has a message, or while no job can be made (a job runs, no card, the display busy: the reason in the summary's place). Runs §5; when the job is made, the form and the picker close onto the Job tab with its preview (D114) |
| Close | Back to the picker; the typed values are kept for the session but not saved |

### 4.1 The text keypad

The Settings keypad (`Entry::number`, D56) returns a number and refuses values out of range.
A generator's form must keep each field's **text as typed** and let the library judge it
(CNC-Tools 15 §20.3, its D70: half-typed text such as `.` or `-` is `Enter a number` there
too). So the form uses a variant, `Entry::decimal`: the same keypad (digits, `.`, `-`,
backspace, Cancel, OK) with the field's limits shown under the value for information, which
returns the text unchanged on OK and refuses nothing. Its text is at most 32 characters. The
limits are the library's own words: the message it gives for a value below the field's minimum
("Between 1 and 3000 mm", "Between 0 and the width").

## 5. Create

1. The values are kept (§6).
2. The job is written to `/lrt/new-job.tmp` by the library, on the worker task (02 §7); once
   whole, the chosen job's preview lets go of the working folder `/lrt/work/`, which is cleared
   as for any new job (02 §5), and the file is moved there under the library's name (`surface-300x200-0.1mm.gcode`, or
   `surface-300x200-0.1mm-keepz.gcode` with the probe off). A failed write leaves the chosen
   job as it was. It takes 0.28 s for the largest surfacing job on the device (06; 3000 x
   3000 mm at 10%, 105 KB). A write that fails deletes the partial file and shows the reason on the form.
3. The file becomes the chosen job, as one chosen from the display SD: Job's file line shows
   `surface-300x200-0.1mm.gcode  7 KB  New Surfacing Job` (the generator's title), and the analysis with the outline
   runs (D75, D77), so the preview, the info line, the transforms and the Outline Check work on
   it as on any job.
4. **Use this job** uploads it to `/sd/fluidtouch/uploads/` (D53), with the overwrite confirm
   if that name is there, and offers it to run once the controller lists it at its size (S6),
   then Run's start panel. A transform of it is uploaded under its new name, as for any job.

The job's own prompts then guide the cut: for surfacing, insert the bit and attach the probe,
the probe, remove the probe and start the router (CNC-Tools 14 §4), each a Prompt on Run (D52).
With the probe off there is one prompt, "Z zero kept for T1 ... - start router", after the
job sets X/Y zero and rises to Z15 above the Z zero already set.

The generated file is not kept anywhere else on the display SD: the working folder is cleared
when another job is chosen, and the same job is made again from the kept values, or chosen
from the controller's uploads folder (D78).

## 6. The values kept

- Each generator's last values are kept as the **texts** typed, not as numbers (CNC-Tools 15
  §20.3: the display has no JS number-to-text), in one file on the display SD,
  `/lrt/new-job-values.txt`, written on Create. One line per field: `<generator>.<field>=<text>`
  (`surfacing.width=300`).
- Not in the settings flash: the working screens never write flash, because a flash write
  flickers the panel (D44). The SD card doesn't.
- A field missing from the file, or a file that can't be read, takes the library's default
  text; a line for a field the generator no longer has is ignored. So a library release that
  adds or removes a field needs nothing here.
- The form opens with the kept texts, or the defaults when there are none.
- **Switches are not kept**: the form opens with each at its default, the probe on, whatever
  the last job did, so a new piece is never cut at an old Z zero by mistake (CNC-Tools D74,
  15 §23; the editor does the same). Probe X and Probe Y are kept as typed, also when the job
  was made with the probe off (they weren't checked then, so a text kept that way may open
  with its message).

## 7. Services

**`Generators`** (`src/services/generators.*`): the list of generators and the common
interface the form and JobService use. Per generator, an adapter gives:

| Call | Does |
|------|------|
| `id()`, `title()`, `description()`, `setup()`, `toolLine()`, `advancedTitle()` | The texts of §3 and §4 |
| `fieldCount()`, `field(i)` | Label, unit as shown, group, limits text, default text |
| `switchCount()`, `switchInfo(i)` | Label, default, the fields it turns off (none for a generator without switches) |
| `setupLine(switches)` | The set-up text for the switches' states (Surfacing: `setup` and `probeSetup` or `keepZSetup`) |
| `messages(texts, switches, out)` | Each field's message for the texts as typed and the switches (through the library's field-value and error calls) |
| `plan(texts, switches, summary, name)` | The summary and file name, or false while a field has a message |
| `write(texts, switches, path)` | The job into a file through the SD writer, with a 4 KB arena of its own (CNC-Tools 15 §20.4: the selected job's analysis holds the main one) |

**NewJobService** (`src/services/new_job_service.*`): the form's values per generator (kept for
the session, §4 Close), the kept values (§6), and §5's steps: the write on the worker task, then
on the main loop the working folder cleared, the file moved in and
`JobService::chooseNew(path, name, size, title)`, which chooses it as a display SD file with the
generator's title as its source; then the usual `Analysing -> Ready` (02 §4).

## 8. Memory and time

Nothing new held: a form is a few labels and 32-byte texts; the write takes 4 KB while it
runs. The summary is the library's plan loop without writing (at most about 4,700 points for
surfacing, 45 ms on the device for the largest job), recomputed only when a field's keypad is closed, not per key.

## 9. Testing

- **Library:** the release's device suite `surfacing` group passes on the display (06), which
  checks every field text, message, file name, summary and file against the editor's.
- **Simulator:** the form from the library's data; every message case typed on the text keypad
  (`.`, `-`, empty, out of range, a probe past the width, then the width changed so it fits);
  the switch off: Probe X and Probe Y greyed with no message, the keep-Z set-up text and a
  `-keepz.gcode` name, and the form opening with it on again; the fold closed at first, its
  title red with a bad advanced value kept, opened and scrolled; Defaults; Create to the
  preview with the analysis and the outline; the kept values after a restart; no card; greyed
  out during a job (fake FluidNC); upload and the start panel.
- **On the device:** a surfacing job made on the display is **byte-identical** to the editor's
  for the same field texts and switch, both with the probe and keeping Z; one of each is cut
  on the machine through its prompts (the keep-Z one after the probed one, at its height).

## 10. State (2026-12-03)

Built on `lrt/m8-new-jobs`: `Generators` (the Surfacing adapter), `NewJobService`,
`Entry::decimal`, the form (`src/app/screens/new_job_form.*`), the New job card, and
`JobService::chooseNew()`.

Checked in the simulator (library 0.7.0-build.116):

- The card and its row from the library's texts; greyed with "Not while a job runs." during a
  job (the fake running the escape wheel) and with the no-card text when the display SD is gone.
- The form from the library's data: defaults 100 × 100 mm, the summary. On the keypad, with the
  library's limits under the value: `.` and `-` give "Enter a number"; Depth 6 "Between 0.01 and
  3 mm"; Probe X 40 with Width 30 "Between 0 and the width", gone with Width 300; Create greyed
  and "Fix the values marked in red." meanwhile.
- The switch off: the keep-Z set-up text (three lines), Probe X and Probe Y greyed with no
  message, a `-keepz.gcode` name; on again when the form is reopened.
- The fold closed at first; opened, scrolled to Stepover, Feed, Plunge, Spindle; Stepover 90 red;
  closed, its title red, "Stepover and feeds · 1 value marked in red".
- Create (Width 250, Stepover 50): written in 15 ms, the form and the picker closed onto Job with
  "surface-250x100-0.1mm.gcode  1 KB  New Surfacing Job" and its preview; reopened with the
  values; after a restart the values came back from `/lrt/new-job-values.txt`.
- **Byte-identical to the editor** (its `buildSurfacingJob()` run with Node on the same field
  texts): `surface-250x100-0.1mm.gcode` and `surface-250x100-0.1mm-keepz.gcode`, the latter also
  as uploaded to the fake's `/fluidtouch/uploads/`; Use this job then opened Run's start panel.

- Defaults with kept values and the probe off: every field back to the library's default, the
  probe on again, the summary for 100 × 100 mm.

Checked on the device by Jeffrey (2026-12-04, §9): the 40 px fields and the scrolling,
a probed surfacing job cut through its prompts and a keep-Z one at the height it set, all
good. Merged into `lrt/main` and tagged `lrt-m8`.
