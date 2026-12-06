# 03 — Screens

First draft. Each screen has a wireframe, a control table, and questions. Sizes are in
pixels on the 800 x 480 display. Touch targets are at least 64 x 56.

## 1. Frame

```
+--------------------------------------------------------------------------------+
|   Setup    |     Job     |     Run     |    Macros    |   Settings             | 56
+--------------------------------------------------------------------------------+
|                                                                                |
|                              screen content  800 x 360                         |
|                                                                                |
+--------------------------------------------------------------------------------+
|       | W X123.45 Y67.89 Z15.00   M X223.45 Y167.89 Z-5.00  | wifi |           | 64
| IDLE  | Probe done. Next: insert the 6 mm end mill            | batt | [ STOP ]  |
+--------------------------------------------------------------------------------+
```

Screen tabs are at the top; the status bar is at the bottom (D27). State and STOP take the
bar's full height; between them, positions are on the first row and the last message on the
second (D39), then a column with WiFi on the first row and the battery on the second (D96).

| Element | Behaviour |
|---------|-----------|
| State | IDLE, RUN, HOLD, JOG, HOME, ALARM, OFFLINE; colour coded |
| Position | Work position and machine position, both always visible, in the status bar |
| Message | The last `[MSG:...]` from FluidNC, as in the classic UI's message box; it stays until the next one. An `error:` reply to a command the display sent on its own (a listing) is not shown (D99), nor FluidNC's reply to the display setting its status reports, "Websocket auto report interval set to 250 ms" (D125). While Run follows a running job, a message from the file is replaced by the file's message at the tool ([11 §6](11-preview.md#6-run-following-the-tool-d79), D92). A notice of the display's own (e.g. "Wait for the jog to finish.") is shown there in amber for 5 s, or until FluidNC sends a message (D38, D39) |
| STOP | Jogging: jog cancel. Otherwise feed hold (`!`), which FluidNC ignores when idle. Always enabled. Resume is only on the Run screen, so it can't be hit by habit. The button is 104 x 52; its touch area extends 10 px beyond it on every side. The 104 x 40 button in the 48 px bar was checked on the device: good |
| Battery | Under the WiFi icon: the battery's level in five steps, a charge symbol while charging, amber at 20% and under, red at 10% and under; nothing when no fuel gauge is fitted ([12 §4](12-battery.md#4-the-battery-icon), D96) |
| Alarm banner | Replaces the status bar: alarm text + Unlock (`$X`). On every screen |
| Offline banner | Replaces the status bar. The text says whether an attempt is under way or when the next one starts. During an attempt: "Connecting to <machine>..." before the first connection, "Connection lost. Reconnecting..." after a drop; Reconnect is greyed out, because it could do nothing. Between attempts: "No answer from <machine>. Next attempt in N s." or "Connection lost. Next attempt in N s.", counting down; Reconnect starts the attempt at once. Once the retries are used up (after 5, 5, 10 and 10 s, D46): "No answer from <machine>. Press Reconnect to try again." or "Connection lost. Press Reconnect to try again."; Reconnect starts again with the same back-off. While joining WiFi: "Connecting to WiFi <ssid>..." (or "WiFi lost. Reconnecting to <ssid>..."). If a job was running when the link dropped, a second line "The job continues on the controller." Retries happen on their own until then ([02 §4](02-architecture.md#4-services)) |
| No-machine banner | The chosen classic machine slot (D57) is empty or not a WiFi machine: says so, with a Settings button that opens Settings > Machine |
| Navigation | Always available. A dot on Run while a job is active. Starting a job switches to Run |
| Splash | At boot, over the whole screen for 2 s or until tapped: the FluidNC logo, "LowRider Touch", "Touch controller for FluidNC", the version (`lrt-m5+3  (af78053, <branch>, modified)`) and "Built <date>, on FluidTouch <version>". The frame is built and the connection started underneath (D104) |

## 2. Setup

Laid out left to right in the order of a session: power on, **home all**, **zero all**, add
stock, **jog** to the start point (with the laser). Choosing and starting the job are on
the Job tab (D33).

```
+--------------------------------------------------------------------------------+
| [H All] [0 All] | [H Z] [0 Z] [H XY] [0 XY] |                 [Unlock] [Reset]  |
+--------------------------------------------+----------------+-----------------+
| [100] |  [<^]   [ ^ ]   [^>]               |  [ Z+ ] [50]   | Limits o X o Y o Z |
| [50]  |                                    |  [    ] [25]   | o Probe          |
| [10]  |  [ < ]  3000    [ > ]              |   1000  [10]   | [ (+) > bit ]    |
| [1]   |         mm/min                     |  mm/min [1]    | [ bit > (+) ]    |
| [0.1] |  [<v]   [ v ]   [v>]               |  [ Z- ] [0.1]  | [ Probe Z ]      |
| [J]   |                                    |                |                  |
+--------------------------------------------+----------------+-----------------+
  H = home icon, 0 = zero icon (a slashed zero), (+) = laser crosshair icon,
  bit = end mill icon, J = joystick icon; arrows as in the classic jog tab

In joystick mode the pad (arrows and feed) is replaced by a round XY joystick, the XY steps
are greyed out, and [J] shows a four-arrows icon that switches back (D42).
```

Exact positions are settled when the screen is built; the order and grouping above are the
spec. Home buttons are green and zero buttons amber; the jog pad is coloured by axis as in
the classic jog tab (X blue, Y green, diagonals teal, Z purple). The jog pad's buttons are
square; Z+/Z- and the step buttons are no larger than needed, leaving space around the
groups (D41).

| Control | Sends | Notes |
|---------|-------|-------|
| Home all / Home Z | `$H` / `$HZ` | Single press |
| Home XY | `$HX`, then `$HY` | FluidNC homes one named axis per `$H` command and refuses another while one runs, so `$HY` is sent once the X cycle has been seen and has ended (back to Idle). An alarm, a reset or a lost connection cancels the `$HY`; so does `$HX` not showing as Home within 3 s (D37) |
| Zero all / Zero Z / Zero XY | `G10 L20 P0 X0 Y0 Z0` / `... Z0` / `... X0 Y0` | Zero all is the everyday one; the other two are smaller |
| Unlock | `$X` | Highlighted in ALARM |
| Reset | soft reset (0x18) | Kept at the far right, away from the jog pad |
| Jog pad | `$J=G91 G21 X.. Y.. F..` | One step from the XY selector per press. The diagonals move one step in X and one in Y. The centre shows the XY jog feed (D41). Presses queue on FluidNC (five presses of 100 mm move 500 mm); STOP cancels them all |
| Arrows / joystick switch | | Under the XY steps; an icon of the mode it switches to. Not remembered: Setup starts with the arrows after a restart (D42) |
| XY joystick | `$J=G91 G21 X.. Y.. F..` every 50 ms while held, jog cancel (0x85) when let go | As the classic joystick tab, XY only: no X-only/Y-only modes, no Z joystick, no speed display. Touching anywhere on the circle moves the knob there. Speed follows the knob's distance from the centre, squared (fine near the centre), up to the classic joystick "Max" XY feed (classic Settings > Jog). Each jog covers the time since the last, so the machine follows the knob. A refused press (e.g. homing) shows the reason, as for other buttons (D38) |
| Z+/Z- | `$J=G91 G21 Z.. F..` | Left of the Z step selector; the Z jog feed is shown between them (D41) |
| Step selectors | | XY: 100, 50, 10, 1, 0.1 mm, in a column left of the pad. Z: 50, 25, 10, 1, 0.1 mm, in a column right of Z+/Z-. The lists are editable in Settings. Setup starts with the default XY and Z steps from Settings (classic Settings > Jog until M3). A step chosen on Setup lasts until a restart and is not saved: Setup never writes to flash (D45) |
| Jog feeds | | Shown on Setup, not changed there. XY and Z jog feeds are set in Settings (classic Settings > Jog until the new Settings page exists, M3) (D35) |
| Laser -> bit | `$J=G91 G21 X33.6 Y-28.2 F..` | Shown as crosshair icon > end mill icon. Offset from Settings (defaults from `laser_offset.gcode`). A jog, so it can be cancelled and leaves G90/G91 alone. XY jog feed |
| Bit -> laser | The reverse move | End mill icon > crosshair icon, same size as Laser -> bit (D21, D41) |
| Probe Z | Opens a pop-up: what it will do (feed, max distance from Settings), [Probe], [Close], result line | Sends `G91`, `G38.2 Z-<max> F<feed>`, `G0 Z<back-off>` (10 mm, its own setting, D43), then restores the G90/G91 that was active. The back-off is queued behind the probe, as classic's retract is, so a miss (alarm) discards it. Classic's probe thickness and retract are not used. Reports the touch point: it does not set zero. Result: "Touched at Z -1.234 work (-81.234 machine)", or "No contact within 10 mm" (D34). For levelling, squaring and test work; jobs probe themselves |
| Limit and probe dots | | From the `Pn:` field of the status report; lit while the pin is active |

Buttons are greyed out only in states that last, so nothing flickers while jogging (D38):

| State | Greyed out |
|-------|------------|
| Offline (any banner but alarm) | Everything |
| ALARM | Everything but Home all, Home Z, Home XY, Unlock, Reset |
| A job runs or is held (S3) | Everything but Unlock, Reset |
| Otherwise (IDLE, JOG, HOME, HOLD without a job, a probe under way) | Nothing |

In the last row, a press that cannot be sent at that moment is not sent; the status bar
shows why instead: "Wait for the jog to finish.", "Wait for homing to finish.", "Wait for
the probe to finish.", "Wait for the machine to stop.", or "The machine is in hold. Reset
or STOP first." Jog and laser presses during a jog are sent and queue on FluidNC. The
services check the same rules before sending anything ([02 §4](02-architecture.md#4-services)).

Not carried over (still in the classic UI): go to XY zero (D25), jog to typed coordinates,
joystick, X/Y probing.

## 3. Job

The top line is the chosen file; tapping it opens the file picker. The rest of the screen
previews that file, transforms it, and hands it to Run (D48).

```
+--------------------------------------------------------------------------------+
| Spoilboard_DogHoles.gcode    789 KB    Controller SD  /jobs           [Change] |
|--------------------------------------------------------------------------------|
|                                                   [Fit] | [Rot L ] [Rot R ]    |
|                   preview  640 x 204   (M5)             | [Flip H] [Flip V]    |
|                                                         | [ Undo ] [Outline]   |
|--------------------------------------------------------------------------------|
| 520 x 864 mm  Z -19..15  T2  90 ops  ~2h10  (M5)          +-----------------+  |
| Preview shows the first 63% of the job   (warnings, M5)   | Use this job  > |  |
+--------------------------------------------------------------------------------+
  The strip right of the preview is M6's (D109, [13](13-transforms.md)); Outline is M7's
```

| Control | Behaviour |
|---------|-----------|
| File line | Name, size, card and folder of the chosen file (a new job: its generator's title instead, 10 §5). With none chosen: "No job chosen. Tap to choose a file." Tapping it, or Change, opens the picker |
| Use this job | A file on the controller's SD: chosen, and Run opens on its start panel. A file on the display SD: uploaded first to `/sd/fluidtouch/uploads/` (D53) with a progress bar and Cancel (which ends it at any point, D112); a file of that name already there is overwritten after a confirm ([05 §5](05-file-workflow.md#5-on-the-controller)); the upload counts once the controller lists it at the right size (S6); then Run's start panel. Greyed out while a job runs (S3) |
| Preview (M5) | Top view. Cuts coloured by depth, rapids thin and dim, stock box, job zero, probe point. Double tap = zoom in at that point; drag (zoomed in) = move; Fit (its corner) = whole job ([11 §4](11-preview.md#4-the-job-preview)). Without a picture it says why, or shows the download and analysis with a bar and Cancel |
| Info line (M5) | Left of Use this job (D83): extents, Z range, tools, operation count, time estimate (D80, with allowances for probes, homing and prompts: D101, D102); the preview's own warnings on the line under it (P3, D82; the transform report's come in M6) ([11 §5](11-preview.md#5-the-info-line-and-the-time-estimate)) |
| Rot L / Rot R (M6) | Rotate 90 CCW / CW per CNC-Tools spec 06 ([13](13-transforms.md)) |
| Flip H / Flip V (M6) | Mirror per CNC-Tools spec 12. "Flip only", with the climb/conventional warning (W-FLIP) shown and confirmed (D70). "Flip and reverse cuts" is potential future work (D123, [15 §1](15-future.md#1-flip-and-reverse-cuts-taken-out-of-m9-d123)) |
| Move (later, D70) | Enter X and Y shift in mm. Preview shows the result against the stock box. Comes once Move is a G-code Editor feature with a device contract |
| Blocked (M6) | If a transform can't be done faithfully: a list of line numbers, line texts and reasons; nothing changes. Warnings only: the same list to confirm, once per job (D108, [13 §3](13-transforms.md#3-the-dialogs)) |
| Undo (M6) | Steps back one transform, down to the original, at most 8 steps; no Redo (each step is a file in the working folder, D108) |
| Outline (M7) | Toggles the preview to the job dimmed with the outline over it: outer edge of the cut, one loop per separate part. Shows "Run outline" in place of "Use this job" ([14 §1](14-outline.md#1-the-outline-view-d110), D110) |
| Run outline (M7) | Uploads the generated outline file (replacing an older one without asking) and opens Run's start panel for it, marked as an outline check: rapids only, no Z, raise the bit first (START asks). After it finishes, the real job is still selected, and Run offers its Use this job ([14 §2, §3](14-outline.md#2-run-outline-d110-d111), D111) |

With transforms (M6), "Use this job" uploads the current step under a name for the net
result of the steps (`name.r90.gcode`, `name.fh.gcode`, `name.r90.fh.gcode`; [13 §4](13-transforms.md#4-steps-undo-and-the-name);
Move's later) into the same uploads folder.

### File picker

Opens over the screen's content (800 x 360); the status bar stays visible.

```
+--------------------------------------------------------------------------------+
| [Controller SD] [Display SD] [New job]   /jobs                 [Up]   [Close]  |
|--------------------------------------------------------------------------------|
| > Clocks                                                                       |
| > Spoilboard                                                                   |
| Spoilboard_DogHoles.gcode                              789 KB          [trash] |
| Clock_Frame_A.gcode                                    212 KB          [trash] |
| ...                                                                 (scrolls)  |
+--------------------------------------------------------------------------------+
```

| Control | Behaviour |
|---------|-----------|
| Card | Controller SD (`$Files/ListGcode`, which lists G-code files and folders) or Display SD (files ending in `.gcode`, `.gc`, `.nc`, `.ngc`, `.tap`, and folders). **New job** (M8): the generators, each opening its form, greyed out while a job runs or with no display SD ([10](10-new-jobs.md)); the picker reopens on it when it was used last (D114). **OneDrive** (M9): the inbox, the app's OneDrive folder, newest first with each file's age; Sign in on the card until signed in ([05 §7](05-file-workflow.md#7-the-onedrive-inbox-m9-d119)) |
| List | Folders first, then files, each by name A to Z (D49); OneDrive: files only, newest first (D119). Tap a folder to open it; tap a file to choose it and close the picker. Opens in the folder last used, for the session |
| Up / Close | Parent folder / back to Job without changing the choice. Shown as icons beside the path, which the four cards leave narrow (M9); hidden on OneDrive and New job |
| Delete (trash) | Asks "Delete <name> from <card>?" with Delete and Cancel (D50), then deletes and refreshes the list. Controller: `$SD/Delete=<path>`. Not offered while a job runs (S3) |
| Errors | Controller offline: the controller card says so and offers the display SD. A list that fails shows the reason in place of the list |

## 4. Run

```
+--------------------------------------------------------+---------------------+
|                                                        | op 4 of 9 ~3:12 left|
|                                                        | [=========>  ]  27% |
|                 preview with progress                  | Elapsed     0:35:12 |
|                   568 x 344 (D91)                      | Left          ~1:35 |
|                                                        | feed 1200 mm/min    |
|                                                        |---------------------|
|                                                        | Feed override  100% |
|                                                        | [-10] [100] [+10]   |
|                                                        |---------------------|
|                                                        | [      PAUSE      ] |
+--------------------------------------------------------+---------------------+
status bar: ... the message that follows the tool ...                  [ ABORT ]
```

The panel (D90, D91): 200 px wide; no file line, no message (the status bar has it), no
rapid override. The captions stay put and the times are right-aligned; the operation's time
left is right-aligned on the "op N of M" row, so neither moves the other (D100). The feed override
buttons are 62 x 52 with 100 in the middle. Finished/Stopped puts Run again and Back to
Setup one above the other. During a job the status bar's STOP reads
ABORT and ends the job; the panel's PAUSE is the only hold.

States of the right-hand panel:

| State | Panel shows |
|-------|-------------|
| Start | After Job's "Use this job": file name, size and folder on the controller, and a large START (`$SD/Run=<path>`, D51). Extents and first tool are added once the analysis exists (M5); they fill in when it finishes, and START doesn't wait for it (D75) |
| Running | As drawn |
| Prompt (HOLD after `M0` with a message) | The message in large type ("Insert T2 1/8in flat endmill, attach probe") in a box over the top half of the preview, headed "Waiting for you"; one large CONTINUE button in the feed override's place. PAUSE stays below (D89, D90). Without a preview, the message in large type on the left as before |
| Paused (HOLD by the user) | RESUME in place of PAUSE |
| Probing | "Probing..." and the probe indicator |
| Finished / Aborted | Result, total time, [Run again] [Back to Setup]. The job's final `M0` is a Prompt like the others; CONTINUE ends the file and Finished follows (D52) |
| No job | Nothing chosen and nothing running: "No job. Choose one on the Job tab." and [Go to Job]. A job started elsewhere (classic UI, FluidNC's web UI) shows as Running |

| Control | Sends | Notes |
|---------|-------|-------|
| PAUSE / RESUME | `!` / `~` | |
| CONTINUE | `~` | Only in Prompt |
| ABORT | soft reset (0x18), then the alarm banner offers Unlock | The status bar's STOP, relabelled ABORT while a job is active (D90). Single press. Not a hold: the panel's PAUSE is |
| Feed override | realtime override commands | value, then [-10] [100] [+10] (D91); 10% steps only (D52); range 10 to 200% |
| Preview | | The job as on Job, the cut so far in bright green over it, marker at the work position ([11 §6](11-preview.md#6-run-following-the-tool-d79), D89). Fit, double tap and drag as on Job. Follows the tool when zoomed in. A Controller SD job with no copy on the display (a restart, or a job started elsewhere) offers its download with a confirm while cutting, from a "Download preview" button under the message; a copy of the right size left in the working folder is used without asking ([05 §2](05-file-workflow.md), D72, D94) |

Notes:

- The current operation text is in the status bar. FluidNC sends a message when it reads the line, up to 50 s before the tool gets there (S3); with a preview of the job the status bar shows the file's message at the tool's line instead (D65, D92). "op N of M" is the operation the tool is in, from the file's operation list (D92). Beside it, "~3:12 left": the operation's time left, to the end of its last move, counted as Run's time left is (the plan x the correction factor, the overrides applied, counting down, stopped at a prompt or a pause; [11 §7](11-preview.md#7-time-left)). Hidden between operations (a tool change) and whenever Run's time left isn't from the plan (D100).
- The router is switched by hand; the display does not show spindle speed or spindle override.
- An outline check uses the same screen, with a banner "Outline check", no feed override, a confirm that the bit is raised before START, and Use this job for the real job when it ends ([14 §3](14-outline.md#3-on-run), D111).
- Until the preview exists (M5), the preview area shows the file name and the current
  FluidNC message in large type (D51).
- Time left: "~1:35" = running time x (100 - percent) / percent, from the controller's
  `SD:` percent (by file position, so rough). Hidden for the first minute and below 2%
  (D51). Replaced by an estimate from the file once M5 has one (D64; S3 showed how rough
  it is). Running time leaves out the waits (a prompt, a pause), so time left stops while
  the job waits for you. A new estimate is taken every 5 s of running time and the one shown
  is the average of the last five, each counted down since it was taken, so it shifts slowly
  (D90). With a segment list, step 2 of 5c replaces this with [11 §7](11-preview.md#7-time-left)
  (D91); the formula above stays for jobs without one.

## 5. Macros

A 4 x 3 grid of 12 slots, each a button with a name and one of the classic UI's 8 macro
colours. A macro is either a file in `/sd/fluidtouch/macros/` on the controller's SD (the
classic folder, so both UIs use the same files, D13) or one command line such as `$H` or
`G0 X0 Y0` (D60). The new UI keeps its own list; it starts empty and does not read or
change classic's (D59).

```
+--------------------------------------------------------------------------------+
| Laser offset: running            [=========-------]  42%     [Resume] [ Stop ] |  strip
+-------------------+-------------------+-------------------+--------------------+
|   Laser offset    |   Park            |   Home XY         |                    |
+-------------------+-------------------+-------------------+--------------------+
|   ...             |                   |                   |                    |
+-------------------+-------------------+-------------------+--------------------+
|                   |                   |                   |                    |
+-------------------+-------------------+-------------------+--------------------+
```

**Strip** (top). With nothing running: a hint ("Tap a macro to run it." or, with no
macros, "No macros yet. Tap Edit to add one.") and Edit on the right. While a macro runs:
its name, "running", the controller's last message, a progress bar for a file (from the
`SD:` percent), Resume while the controller holds (an M0 in the macro, or a feed hold), and
Stop. Afterwards "done" or the reason it stopped, until the next macro runs or 10 s pass.
Edit is there whenever Stop is not, also beside "done" or "stopped".

**Running** (D61). A tap runs the macro when the machine is idle with no job (as Zero). A
file runs with `$SD/Run=/sd/fluidtouch/macros/<file>`; a command is sent as it is. The
macro stays on Macros: Run does not take a macro file as a job, also one started by the
classic UI or FluidNC's web UI (any file under `/fluidtouch/macros/`). While it runs the
other macros, Run's start and the moves on Setup are locked, as during a job, and the run
dot shows. Stop is a soft reset (as Abort; the controller is in alarm afterwards if it was
moving). A command counts as running while the controller is not idle after it, and done
once it is idle again (or has stayed idle for 1.5 s).

**Edit mode.** Edit turns the strip's button into Done and shows every slot, the empty ones
with a "+". Macros don't run in edit mode. Tapping a slot opens a pop-up:

- Name (keyboard pop-up, up to 23 characters).
- File or Command. File: a button with the file's name, which opens the list of files in
  `/sd/fluidtouch/macros/` (the name is filled in from the file name when it is empty).
  Command: the line (keyboard pop-up, up to 95 characters).
- Colour: the 8 swatches.
- Move left and Move right: swap with the neighbouring slot (also across rows), so the
  order can be changed.
- Clear empties the slot; Close shuts the pop-up.

Changes show at once and are written to flash, as one record, when Done is tapped or
Macros is left, and only if something changed (D44). Editing is possible offline; the file
list then says the controller is not connected.

## 6. Settings

A column of page buttons on the left (Machine, Jog & Probe, Display, Tools); the chosen
page fills the rest and scrolls when it is taller than the screen (D54).

Values are changed in place and written to flash when Settings is left: another tab, or a
restart from Tools. Only the keys that changed are written (D44, D55). Changes made and not
yet left behind are lost if the display is switched off on the Settings tab.

A number is changed by tapping it (the jog feeds also have -/+ buttons, D58): a keypad pop-up (digits, `.`, `-` where allowed,
backspace, Cancel, OK) with the allowed range under the value. A value out of range is
refused on OK with the range in red. Text (names, WiFi, address) opens a keyboard pop-up
(D56).

| Page | Contents |
|------|----------|
| Machine | Machine picker (D57, kept as a feature, D124): the four classic slots by name, marked "(empty)" or "(not WiFi)". For the chosen slot: name, WiFi network, WiFi password (shown as stars), FluidNC address, port. An empty slot can be chosen and filled in here; it becomes a WiFi machine with classic's jog and probe defaults. A machine with no name is called "Machine N" in messages. Saving a change of slot, WiFi or address reconnects at once (the name alone does not). Greyed out while a job runs, so the connection can't be changed under it |
| Jog & Probe | XY step at start and Z step at start: the step lists as buttons; the one tapped is the step Setup starts with. The lists themselves are not changed here (D58). XY jog feed, Z jog feed, joystick feed at full deflection, each with - and + buttons beside the value that change it by 100 mm/min; tapping the value opens the keypad. Probe feed, probe maximum distance, probe back-off. Laser offset X and Y (laser crosshair to bit, D11). Setup picks up new values the next time it is shown; the step chosen there goes back to the start step |
| Display | Brightness: a slider from 25 to 100% in steps of 5. Dimming goes to a quarter of the brightness, at least 5% (stored in classic's `pm_dim_bri`; classic's own Power page rounds both up to its choices) (D58). Dim after: off, 15, 30, 45 s, 1 min, 90 s, 2, 5 min. Screen off after: off, 1, 2, 5, 10, 15, 30, 60 min. Deep sleep after: off, 5, 10, 15, 30, 60, 90 min. Rotate 180: off/on. Same keys and choices as classic Settings > Power and General. Brightness changes while the slider moves; the timers follow classic's rules (screen off at least 10 s after dim, deep sleep at least 60 s after screen off), and a choice that breaks them moves the later timer, and later choices that would break them are greyed out. Rotation takes effect after a restart, which the page says |
| Tools | In this order (D124). Terminal: a command field and Send, the last 6 lines under them (the sent line, then FluidNC's replies), their space left out until a command has been sent (D124); Send greyed out offline and during a job (D105). OneDrive: signed in or not, Sign out (05 §7). Settings backup: Back up and Restore (§6.1, D121). Restart: Restart into classic UI, Restart. **Development**, a fold closed whenever Settings opens: Position log: Off / On (D62), with the last log's file name and rows, or why it stopped; Library tests: Run, with progress, then the summary and the first failure; greyed out while it runs or a job runs (D73, [04 §2](04-gcode-library.md#2-the-device-test-suite)). About, under the fold: the LowRider Touch version as on the splash (D104), the build date and FluidTouch version, FluidNC address and version, display IP and WiFi signal, free RAM and PSRAM, time since start, and the battery: percent, voltage, and charging or the discharge rate, or "No battery gauge found" ([12 §4](12-battery.md#4-the-battery-icon)) |

The spec's earlier Files page (file manager, copy to controller, inbox address) is not
built: the Job picker lists and deletes on both cards, "Use this job" copies to the
controller, and the inbox address comes with M9. Travel X/Y/Z comes with the Move screen,
which is the first thing to use it. The terminal is on Tools (D105).

### 6.1 Settings backup (M9, D121)

One file on the display SD, `/lrt/settings.json`, holds every setting the new UI uses, so a
display that was erased or replaced is set up again with one tap. Classic Settings > Backup
(`/fluidtouch_settings.json`) stays as it is, for the classic UI.

**In the file** (JSON, `"format": 1`, with the LowRider Touch version that wrote it):

- The machine in use: its slot (D57), name, WiFi network, FluidNC address and port. **Not** the
  WiFi password.
- Jog: both step lists, the start steps, the XY and Z jog feeds, the joystick feed.
- Probe: feed, maximum distance, back-off. The laser offset.
- Display: brightness, dim after, screen off after, deep sleep after, rotate 180.
- Position log on or off.
- The 12 macros (D59), empty slots included.

**Not in the file:** the WiFi password, the OneDrive sign-in, the other classic slots, the
new-job values (already a file on the same SD, 10 §5).

**Tools > Settings backup** has **Back up** and **Restore**, with a line under them: what the
file on the SD holds ("Backup on the display SD: Shapeoko at 192.168.1.50, 9 macros, made by
lrt-m9."), "No backup on the display SD." or why it can't be read. The display has no clock, so
the file shows no date. Looking at the file mounts the display SD when nothing has yet (it isn't
mounted at boot), as the Display SD card does; while an upload reads the card it says so.

- **Back up** first saves what is on the Settings pages (as leaving Settings does), then writes
  the file. When one is there already it asks first: "Replace the backup on the display SD?"
  Cancel / Replace. Then "Settings backed up to /lrt/settings.json."
- **Restore** asks "Restore the settings from the display SD? The display restarts." with the
  file's line, Cancel / Restore. It writes the values (only the keys that differ, D55) and
  restarts into the new UI. The machine goes into the slot the file names, which becomes the
  one in use; the slot's stored WiFi password is kept when the WiFi network is the same, else
  emptied: the question then adds "The WiFi password isn't in the backup: type it on
  Settings > Machine after the restart."
  A file that can't be read, has another format, or a value outside the range its Settings
  field allows is refused whole, with the reason, and nothing is written.
- Both are greyed out while a job or a macro runs.

State (2026-12-06): checked in the simulator (Back up, Replace, Restore with a changed network
and with the same one, into an empty slot, a value out of range refused with nothing written)
and on the device (Jeffrey, 2026-12-06): works.
