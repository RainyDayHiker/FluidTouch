# Handoff — state as of 2026-12-06 (M9 done and merged)

Sections 1 and 2 are rewritten at the end of each working session.

## 0. Pick up here (2026-12-06)

**Nearly flat arcs (D126, 2026-12-08, branch `lrt/m9-flat-arcs`):** FreeCAD's clock hands
have near-straight arcs with centres hundreds of km away, which pushed the segment list's step
to 20 to 41 mm (garbled preview) and turned those arcs into km-sized full circles (estimates of
weeks). They are now stored as straight moves (11 §3). Checked with the host test and in the
simulator (both hands previewed correctly, ~14 and ~17 min); **not yet seen on the device.**
The post-processor change (G1 for such moves) is written up for `lowrider_post`, outside this
repo.

**M7 (outline check, [14](14-outline.md), D110 to D113) is done (2026-12-03):** checked in
the simulator (14 §7) and on the device by Jeffrey, all good. Merged into `lrt/main` and tagged
`lrt-m7`. Found and fixed on the way: an upload's Cancel after the last byte left Run outline
greyed out (D112, simulator); the operation's time left showed "~0:01" through a tool change
instead of hiding (D113, from the device).

**Still to see on the device:** D113, the time beside "op N of M" gone while a tool change's
prompt waits and back for the next operation (checked in the simulator only).

**M8 (New jobs, [10](10-new-jobs.md), D78, D107, D114) is done (2026-12-04):** the New job
card, New Surfacing Job's form, Create into the working folder and the preview, the kept values,
the picker reopening on what was used last. Checked in the simulator (10 §10, both jobs
byte-identical to the editor's) and on the device by Jeffrey (10 §9: the 40 px fields and the
scrolling, a probed job and a keep-Z one cut through their prompts), all good. Merged into
`lrt/main` and tagged `lrt-m8`.

**M9 (inbox and polish) is done (2026-12-06):** merged into `lrt/main` and tagged `lrt-m9`
(the inbox alone was tagged `lrt-m9-inbox`). The inbox and settings backup (03 §6.1, D121)
are checked on the device. "Save to CNC inbox" is done in CNC-Tools (D120). Settings tidied
at the end (D124): the machine picker stays; Tools is Terminal, OneDrive, Settings backup,
Restart, a Development fold, About; the Draw test is gone. The status bar leaves out FluidNC's auto report
interval reply (D125). All checked on the device (Jeffrey, 2026-12-06); tagged `lrt-m9.1`. Flip with reverse cuts is taken out (D123) and described in
[15](15-future.md) with the other unscheduled items.

How M9 went: spike S5 first; the inbox is the app's
own OneDrive folder (D115); S5 runs as Settings > Tools > OneDrive test, device only (D116),
with a PC check, `specs/spikes/s5_onedrive.py`. Written and built; the test screen is checked
in the simulator (which has no HTTPS). The app is registered; the PC check and the device
test passed (06, S5 results): **the inbox is OneDrive directly (D118)**, with mbedTLS in PSRAM
(D117). The inbox (05 §7, D119; the editor's side D120) is built and **checked on the device**
(05 §7 State, 2026-12-05). The flicker, a lot during a download, some in normal use, is left for
later (Q28 has what to try). The user guide is `docs/lowrider-touch.md` (D122), its pictures
taken in the simulator with the fake controller (`docs/images/lrt/`); retake them when a
screen changes.

**Next:** M10 (battery gauge, [12](12-battery.md)) once Jeffrey has fitted it and run its
hardware check (12 §6).

**Still open (not blocking):** the display SD's write errors (errno 5 on the first download
after boot, D86 retries it): watch whether they show up again.

## 0a. M5 notes (2026-11-27, kept for reference)

**M5 is done (2026-11-27).** Every part is merged into `lrt/main`: 5a to 5c, D98 to D103,
and the boot splash with the version from git (D104) and Settings > Tools > Terminal (D105)
from `lrt/m5f-splash-terminal`. Jeffrey's device checks on 2026-11-27 closed the open ones:
D100 (the operation's time left, hidden at a tool change), D101 and D102 (Run's time left
steady after the first probe; the Job screen's time with the allowances), D104 and D105.
D99's restart at a prompt shows "Another interface is busy" instead of the prompt's text,
with Continue working; kept as is (D106). Tags `lrt-m5` and `lrt-m6` (2026-11-30, the merge
of `lrt/m6-transforms`) are pushed.

`lrt/m5c-run` (5c, D89 to D94, D98 to D100) is merged into `lrt/main` (2026-11-27). 5c ran on
the device on 2026-11-26 (Jeffrey, the Third Wheel job from the Controller SD, unmodified);
D98 is checked on the device (2026-11-27); D99 and D100 in the simulator only.

**The Third Wheel's time left (2026-11-27):** its estimate is 30.8 min, what Run showed at
the start, so the estimate wasn't short. The climb was the correction factor taking the
start's probe (about 20 s of running time the plan had nothing for) as slow cutting: the
first pocket is only 2 min, so the factor went to about 1.2. D101 gives probes (20 s) and
homings (10 s) fixed allowances and leaves the time across them out of the factor; D102 adds
45 s a prompt to the Job screen's time. CenterWheel replayed with them: time left starts at
74.1 min (76.5 really), the factor 1.01 at 3 min (was 1.12), within 1.2 min of the truth
from 15 min on (was 1.9); each operation's time left within 0.5 min. The Job screen shows
~1h19 for CenterWheel (the job took 81.8 min with its prompts), ~38 min for Third Wheel.
Simulator: the info line "13 ops ~1h19", PreviewService logs "3 probes, 3 homings, 7 prompts:
405 s allowed". On the device: the Job screen's time, and Run's time left on a job with tool
changes (it should no longer climb after the first probe).

**D100 (2026-11-27):** Run shows "op 4 of 13 ... ~3:12 left", the time to the end of the
operation's last move, counted as Run's time left (11 §7). Simulator: CenterWheel on the
fake, "op 1 of 13  ~7:22 left" then "~7:12 left" ten seconds later, the op text not moving.
Replay (`tools/host_tests/replay.sh` with the CenterWheel log): within 0.7 min for each of
the 13 operations, a minute in and halfway. Not seen yet: the time hidden between
operations (a tool change), and anything on the device.

**Device results (2026-11-26, Jeffrey):**

1. **The preview follows the cut:** good.
2. **The message follows the tool:** the status bar is not ahead of the cut.
3. **"op N of M"** matches the operation being cut.
4. **Time left:** started at about 30 minutes, short as expected, and went up a good deal. The
   real total isn't known (the display was restarted for the next test).
   **A full job's position log (2026-11-27, Jeffrey: `CNC_CenterWheel-001.csv`, a different
   job, 13 operations, three tools):** 81.8 min from start to Program End, 76.0 min of it
   running (Run and Home), 5.3 min held at prompts. Per operation, the logged path length over
   the operation's usual feed (1200, 660, 330 mm/min) gives 70.9 min against 74.8 min run, so
   acceleration costs only about 5% on this job: the machine is below 90% of the feed for
   1 to 24% of each operation's time.
   **The display's estimate against it** (`CNC_CenterWheel.gcode`, a host build of
   SegmentList, RunTracker and TimeLeft, rates 9000/9000/900): 72.6 min against 74.8 min of
   cutting, 3% short; each operation within 1 to 8% (the pockets 1.2 and 1.4, with the most
   time below the feed, the furthest). Replaying the log's positions through the tracker and
   TimeLeft (overrides 100%, running = Run and Home): time left starts at 72.6 min against
   76.5 min really left (probing and homing included), is 3.7 min high at 3 min while the
   factor settles at 1.12, and from 15 min on is within 1.8 min of the truth (factor 1.05 to
   1.08). So the estimate and D91/D92's constants hold on this job. The Third Wheel's "30 min
   and went up a good deal": explained above (D101).
   The `SD:` percent is far from time (24% at 47 min, 74% at 64 min), as 06 found.
5. **Download during a cut (D72's open question): answered.** Downloading the job's preview
   while it cut did not disturb the motion. The confirm no longer says only a small file was
   tried (05 §2).
   **The copy after a restart was not found:** the display offered the download although
   the job had been fetched for its preview before. Most likely the controller refused the
   size listing during the cut (not confirmed: no serial log at the machine). D98 offers the
   copy of that name in the confirm, with the controller's reply beside the button, which will
   show the cause on the device.
6. **Memory:** `PreviewService: segment list 655360 bytes (largest free block 1048564)`.

The axis rates on the real machine are `9000 9000 900 mm/min`, matching the config's
`max_rate_mm_per_min` (Jeffrey).

**D98 on the device (2026-11-27, Jeffrey):** restarting the display mid-job worked as
expected: the reason beside "Load preview", the confirm offering Use the copy, and the preview
from the copy with no download. This confirms the controller refuses the size listing during a
cut. Still to try on the device: a prompt's text surviving the restart (D99); Jeffrey will
report it if it doesn't.

**Found in the simulator and fixed (D99; the device check is the prompt above):** a refused listing's `error:8` line became
FluidNC's last message (upstream's `FluidNCClient` stores every `error:` line in
`last_message`) and replaced a prompt's text on Run and the status bar's message. The new UI
now reads `MachineService::message()`, which passes over an `error:` reply to FileService's
own commands. Checked in the simulator (the prompt's text stays; the log says
`MachineService: error:8 answers the display's own command; not shown`). On the device, the
same restart check above should keep the prompt's text.

**Settled (D103, 2026-11-27):** line numbers stay off; the note for CNC-Tools is
[outgoing/cnc-tools-line-numbers.md](outgoing/cnc-tools-line-numbers.md) (Jeffrey passes it
on). No upstream issue for D88. The choices made without review are kept.

**Still open (not blocking):**

- **The display SD's write errors** (errno 5 on the first download after boot, D86 retries
  it): cause still unknown; watch whether it shows up again.

**Battery gauge (M10, [12](12-battery.md), D95 to D97), specified 2026-11-25, not built.**
Jeffrey has ordered the gauge (Adafruit MAX17048, 5580) and cable (4424). He fits it and runs
the hardware check (12 §6: cable pin order, polarity, 0x36 in the boot log's I²C scan, touch
unaffected); then build it on `lrt/m10-battery` from `lrt/main` in the order of 12 §7. It
doesn't touch upstream code and doesn't depend on M5.

Older open questions (Q2 to Q20, OneDrive inbox and Move) are in
[07](07-decisions.md#open-questions); none of them blocks M5.

## 1. Where things stand

**M1 to M5 are done and checked on the device** (M5 on 2026-11-27). **M6 (transforms) is
started** (2026-11-28, branch `lrt/m6-transforms`): spec [13](13-transforms.md) drafted with
D108 (net-result names, warnings once per job, Undo to the original, 8 steps, no Redo, the
summary on the warnings line) and D109 (the strip right of a 640 x 204 preview). **Built
and checked in the simulator** (13 §9): all four transforms equal the editor's output byte for
byte, the dialogs, Undo, the 8 steps, the net names. **Run on the device (2026-11-29,
Jeffrey):** everything in 13 §8 worked, Use this job and Cancel included (13 §9). Two
display faults found there are fixed on the branch (a double-encoded "°" in the progress
title; the bar going back once during the check), simulator checked. Open:

- **Run's time left on the rotated CenterWheel** (`CNC_CenterWheel_r90-001.csv`, Jeffrey: "started
  good, went up for a bit, then came down"): replayed against the file that ran (Jeffrey's
  `SwingTime/FreeCAD/CNC/CNC_CenterWheel.gcode`, rotated on the host: 12,363 of 12,715 lines
  changed). The tracker follows all 18 operations; from 15 min on time left is within 1.2 min
  of the truth, each operation's within 0.4 min, the factor 1.03 to 1.05. The rise: from 2 to
  about 3.5 min of running time the value goes up about half a minute (72.1 to 72.7 min) while
  the factor starts learning (CORRECT_AFTER_S, 2 min) and moves from 1.00 to 1.03, then counts
  down. It moves toward the truth (it started 2.3 min short, the estimate being 3% short), so
  it is D91 working, not a fault; nothing changed. The rotation doesn't affect the following.
- D100's operation time at a tool change: on the device (2026-12-03, Jeffrey) it showed
  "~0:01" instead of hiding (the M0 has no move, so the match stayed on the operation's last
  move). Fixed as D113 (hidden at a prompt and once spent); checked in the simulator (hidden at
  the escape wheel's tool change prompt), not yet on the device.
- D102 confirmed again: the Job screen's time was within a few minutes on an 80 min job. Then M7, M8; M10 (the battery gauge) once Jeffrey has fitted it and run
its hardware check; M9 (inbox, starting with spike S5).

**M7 (outline) started 2026-11-30** on `lrt/m7-outline`: spec [14](14-outline.md) drafted
with D110 (the Outline view over the dimmed job, Run outline replacing an older outline file
without asking) and D111 (the bit raised by hand with a confirm before START; Use this job on
Run's panel when the outline ends). **Built and checked in the simulator** (14 §7): the
outline files of both reference jobs equal the editor's byte for byte, the view, the blocked
list, the warnings confirm, Run outline, the run and Use this job from Run's end. Not run on
the device yet. **2026-12-01:** the simulator gaps closed (14 §7): a Controller SD job's
outline, the outline file replaced without asking, the replace confirm on Run, Cancel during
the uploads. That last one found a bug, fixed as D112 (a Cancel after the last byte left the
upload "done" and Run outline greyed out until a restart). **On the device (2026-12-03,
Jeffrey): all good** — the Outline view, Run outline with the confirm and the trace, the run's
panel, the end panel's three buttons with Use this job running the job, Cancel during an
upload. Next: merge into `lrt/main`, tag `lrt-m7`.
Also fixed on this branch: the Job screen's file line and warnings line wrapped
onto a second line instead of ending in "..." (seen in M6 with a long net name). The rest of this section and
§2 are the history up to M5, kept for reference.

Git: `main` (equal to `upstream/main`) and `lrt/main`, locally and on the fork, in sync.
CI (`build-lrt.yml`) passed on the last Setup commit. Tag `lrt-m2` marks the build on the
machine (the merge of `lrt/m2-setup`, 80b3abe). Use
`gh run list -R RainyDayHiker/FluidTouch --branch lrt/main --limit 1`: without `-R`, `gh`
looks at upstream's repository.

What exists on `lrt/main`, besides the M1 chassis (platform edits listed in
[02 §2](02-architecture.md#2-changes-to-kept-code), frame, banners, fake FluidNC, CI):

- **Setup screen** ([03 §2](03-screens.md#2-setup), D33 to D45): home all/Z/XY, zero
  all/Z/XY, Unlock, Reset; XY steps in a column and a square 3 x 3 jog pad that shows the XY
  feed, swapped for an XY joystick by a button under the steps; Z+/Z- with the Z feed between
  them and the Z steps; limit and probe pin dots; laser to bit and back; Probe Z pop-up
  (touch point as work and machine Z, then a 10 mm back-off).
- **Status bar** 64 px: state, WiFi, STOP full height; positions and the last FluidNC
  message between them; the display's own notices ("Wait for the jog to finish.") in amber.
- Buttons grey out only offline, in alarm and during a job; a press that can't go through
  now is not sent and the status bar says why (D38).
- **`MachineService`** actions and rules (`canHome`, `canZero`, `canMove`, `busyReason`);
  Home XY sends `$HX`, then `$HY` from `poll()`. **`SettingsService`** reads classic slot 0
  and the `lrt` keys (`laser_x`, `laser_y`, `probe_back`) once and keeps them in RAM.
- **Icons** of the new UI's own (zero, crosshair, end mill, joystick, arrows): A8 images
  drawn by `src/app/icons/make_icons.py`; run it after changing an icon.
- The fake FluidNC queues G-code lines sent back to back (needed for G91, G38.2, G0, G90).
- **Reconnecting backs off** (D46): retries after 5, 5, 10 and 10 s, then the banner asks
  for Reconnect. Checked in the simulator; not yet on the device (lrt-m2 predates it).

Checked on the device (2026-11-17): the reconnect fix (screen stays responsive with the
controller off), layout and touch sizes (could even go smaller), laser moves in both
directions, joystick, probe with back-off, Home XY, default steps from classic Settings >
Jog, no flicker on step presses.

Learned on the device: **any flash access (NVS read or write) makes the RGB panel flicker**,
because it stalls the panel's reads from PSRAM. Classic's `saveMachine()` rewrites every key
of every machine. The working screens therefore never write, and settings are read once (D44,
[02 §3](02-architecture.md#3-ui-mode)). The new Settings screen (M3) must save on an
explicit action and write only the keys that changed.

FluidNC has no command that homes X and Y together without Z: `$HXY` is not accepted. Home XY
stays X then Y (D37); `$H` homes XY in one cycle as the machine's config sets it.

Known gaps, deliberately left:

- Settings are read once at boot: values changed in classic Settings show after a restart
  into the new UI, which is how the UI switch works anyway.
- Not tested: loss of WiFi (the simulator's WiFi is always up; left until it shows up as a
  bug); the classic UI's upload against the fake FluidNC's HTTP.
- The fake FluidNC ignores the `P` word on `G38.2` and skips `$` lines inside a file.

Spikes: S1, S2, S3 and S4 done (S3 and S4 on 2026-11-18, results in [06](06-test-and-spikes.md), D64 to D66, Q22 open); S5 before M9, the inbox (D32, D78).

## 2. Next steps

1. **M3 in progress** ([08](08-milestones.md)). Job and Run (D47 to D53) and Settings
   (D54 to D58: Machine with a temporary slot picker, Jog & Probe, Display, Tools; saved
   on leaving Settings) are checked on the device by Jeffrey (2026-11-17, "all good") and
   merged into `lrt/main`. Layout tweaks to Job and Run wait for the preview. Macros
   (D59 to D61) is checked on the device by Jeffrey (2026-11-17, "all good") and merged
   (the fake FluidNC has sample macros in `/sd/fluidtouch/macros`, one holding at an M0).
   The position log (D62, Settings > Tools, CSV in `/logs` on the display SD) is built on
   merged. On the device it recorded the S3 run (2026-11-18): 1,322 rows, every message,
   no write error; Tools showed the status and no flicker was noticed (Jeffrey). S3 and S4
   are done and written up in [06](06-test-and-spikes.md); D64 to D66 follow from them, and
   Q22 (how Run finds the tool's line) is left open for M5. **M3's exit check is met**: a
   real job ran from the new UI with no fallback to classic (Jeffrey, 2026-11-18). Review
   each screen's control list with Jeffrey before building it.
2. **M4: the G-code library is built in CNC-Tools** (D67, [04](04-gcode-library.md)). Its
   spec is CNC-Tools `gcode-editor/specs/15-cpp-core.md`, revision 5 (2026-11-18, reviewed
   by both sides, no open questions; branch `spec/cpp-core` there). Phases: C0 (TS prep),
   C1 (read), C2 (Rotate, Flip only), C3 (outline); Move waits for the editor (D70). This
   repo's part starts when C1's release is promoted (D69): the copy script from a named
   release version, `.gitattributes` for the copies, the test firmware running the device
   suite from the SD card (results in 06), the SD reader and arena, the fallback font.
   **Library version in use: 0.0.1-build.64 (C1, promoted 2026-11-19).** Integrated:
   `tools/gcode_core.py` (fetch, check, data), `lib/gcode/` and `src/services/gcode_device/`
   copied and checked in CI, the library in the firmware and simulator builds, the device
   suite on Settings > Tools (D73). **The suite passes on the device** (57 of 57,
   2026-11-19, Jeffrey) as on the PC. Its `perf` figures are in 06: analysing the 789 KB
   reference job takes 8.4 s on the device, about half of it reading the card. A reader
   that scans 16 KB chunks (`lrt/m4-sd-reader`) gained only 4 to 8% (7.8 s): the display SD's
   SPI clock is 4 MHz (upstream's `UploadManager::init`), which caps reads near 500 KB/s.
   D74 raises it to 20 MHz, falling back to 4 MHz: on the device the suite passes 57 of 57
   at 20 MHz, reads at about 1 MB/s, and the reference job analyses in 5.0 s (06). Not yet
   checked on the device at 20 MHz: an upload from the display SD in the classic UI, other
   cards.
   **Library version in use: 0.1.0-build.70 (C2, Rotate and Flip, 2026-11-20)** (until 0.2.0, below). Copied and
   built (firmware and simulator); the suite passes 162 of 162 on the PC, in the simulator
   and **on the device** (6:03, 2026-11-20, Jeffrey). Rotate CW on the reference job: check
   8.0 s, apply 11.5 s (06). Budgets set: analysis D75, transforms D76 (04 §5). CNC-Tools answered the C2
   notes in spec 15 revision 11 (`applyChecked()`, `FileChanged`, the manifest's phase).
   **Library version in use: 0.2.0-build.84** (C2 with `applyChecked()`, 2026-11-21; a
   pre-release on GitHub): 162 of 162 on the PC, in the simulator and on the device (6:47,
   2026-11-21, Jeffrey). `applyChecked()` on the reference job: 3.7 s against apply()'s
   11.8 s, so a transform with its new analysis is about 17 s (06).
   **Library version in use: 0.3.0-build.87** (C3, the Outline Check, 2026-11-21, marked
   latest): 288 of 288 on the PC, in the simulator and on the device (8:31, 2026-11-21,
   Jeffrey). The outline in the preview's analysis (D77) makes it 68% longer for the
   reference job (7.7 s against 4.6 s); the arena peak, 321 KB, fits 512 KB (06). Kept so for
   now (D77, 2026-11-21); building it on request is the fallback if large previews feel slow.
   The library side of M4 to M7 is now in hand (C1 to C3).
   **Library version in use: 0.4.0-build.100** (New Surfacing Job, 2026-11-21, marked
   latest; also `fieldValue()` and the R half-circle fix, CNC-Tools D70, D71): 294 of 294 on
   the PC, in the simulator and on the device (9:01, 2026-11-21, Jeffrey). The largest
   surfacing job is written to the display SD in 0.28 s (06). The library side of M8 is in
   hand; its API matches spec 10 (`surfacingForm()`, `fieldValue()`, a 4 KB write buffer).
   The suite's SD writer now removes every `*.tmp` it closes (the new `perf-surfacing.tmp`
   as well as `perf-write.tmp`).
   **Library version in use: 0.7.0-build.116** (2026-11-28, branch `lrt/m8-gcode-070`): New
   Surfacing Job gains Probe X and Probe Y (nine fields) and a "Probe the surface for Z zero"
   checkbox (unticked: `-keepz.gcode`, the Z zero kept); suggested names end `.gcode`; a file
   with an N word on each line now has operations (CNC-Tools 09 D75, from
   [outgoing/cnc-tools-line-numbers.md](outgoing/cnc-tools-line-numbers.md)). 296 of 296 on
   the PC, in the simulator and on the device (Jeffrey, 2026-11-28, 7:30); the segment host
   test 122 files, 0 failures. Nothing
   here uses the surfacing API yet. Spec 10 is updated for it (D107, 2026-11-28): the nine
   fields, the probe checkbox (not kept, greys Probe X/Y when off), the set-up text per state,
   the `.gcode`/`-keepz.gcode` names, and the advanced group as a fold closed at first.
   **Library version in use: 0.8.0-build.122** (2026-12-06, branch `lrt/gcode-080`): a
   release for the editor's CNC Inbox and Settings (CNC-Tools D76); the library and the
   device runner are unchanged apart from the version (only `version.h`, `library.json` and
   the manifests differ). Builds for the simulator and the device; the suite was not rerun.
   **New jobs (M8, spec 10, D78)**, designed 2026-11-21: generators, starting with New
   Surfacing Job (CNC-Tools 15 §20, revision 15 reviewed; library 0.4.0 integrated, above). CNC-Tools
   answered `specs/outgoing/cnc-tools-generators.md` in spec 15 revision 16 (the form's texts
   in core, `fieldValue()`, §12.6's shape for every generator). Q26 and Q27 answered (D78): no copy
   kept on the display SD; New job is a card in the picker. **C3's design note (15 §18) is reviewed** (revision
   12, 2026-11-21, D77): the outline is built in the preview's analysis, identical to the
   editor's. Done ahead of C1: the fallback font and the
   display-text rule (D71), checked in the simulator only (a UTF-8 file name and message
   with `É – ° … “ ” — ½ © Å` on Job and Run; the Latin-1 conversion by a host test); not
   yet seen on the device.
3. **M5 (preview) designed** in [11](11-preview.md), 2026-11-21: Q22 answered as D79 (`Ln:`
   when the file has N words, else position matching), the time estimate on the display
   (D80), no "fits from here" (D81). Its §9 (P1 to P4) accepted (D82). **Part 5a** (fetch and
   analysis, `PreviewService`; branch `lrt/m5a-fetch-analyse`) is built and checked in the
   simulator (download, analysis, Cancel, Retry, a new choice mid-download, a name with
   spaces, a 404, no card, a choice during a cut). Checked on the device 2026-11-22
   (Jeffrey): the reference job analysed in 6.5 s with the outline (D75 expected about 7.7 s
   from 06's `perf`), Cancel and Retry, a display SD file analysed in place, and the library
   tests all passing with a job chosen. The download time wasn't noted. Merged.
   **Part 5b** (segment list, Job preview, info line and estimate; D83 to D88) is checked
   in the simulator (the reference jobs, an inch job, a 2 MB job truncated at 80%, zoom and
   Fit, the warnings, Cancel and Retry, the axis rates from the fake), by the host test of
   the packing (121 files), and on the device 2026-11-22 (Jeffrey): DogHoles downloads in
   1.6 s, analyses in 7.4 s (SD reads 1.2 s, packing 0.5 s), draws in 0.2 s; double tap
   zooms, drag moves when zoomed in (D85), Fit. Found and fixed on the device: the packer was
   slow from PSRAM (hot code in IRAM, tokens only on lines with F, N or P), the CPU caches
   at their largest (D87: the library back to 5a's 6.4 s), and LVGL's draw buffers 1.15 MB
   each instead of 768 KB (D88: the segment list now gets its 640 KB, 2.09 MB free before
   the arena). Download writes to the display SD failed three times with errno 5 (I/O) at
   31 KB, 175 KB and 718 KB, card nearly empty; the D86 retry recovered the last one on the
   device. Cause unknown; nearly every download so far was the first after a flash, so that
   says nothing. Merged 2026-11-22.
   **Part 5c** (Run tracking, [11 §6](11-preview.md#6-run-following-the-tool-d79), branch
   `lrt/m5c-run`), in four steps: (1) Run's preview with the cut so far, the marker, position
   matching, zoom and following (D89; built, checked in the simulator with the fake's
   playback and by the host test of `RunTracker`; not yet on the device), then D90 after
   Jeffrey's look at the screenshots (no file line, panel message or rapid override; STOP
   reads ABORT during a job; time left averaged and stopped while waiting), then D91 (panel
   200 px, preview 568 x 344, override buttons -10 100 +10; ABORT pressed in the simulator
   ends the job); (2) the message following the tool, op N of M, time left from the estimate
   as D91 describes it (11 §7): done as D92, without the planned listener event (the file's
   own messages instead); checked in the simulator (a job with a message per move: the status
   bar on the tool's step while the controller had read 7 ahead; DogHoles' op numbers) and by
   the host test; the time model's accuracy only against simulated runs, so the device's
   first real job is its test; (3) `Ln:`: done as D93 (the platform change in 02 §2; the
   fake sends it), checked by the host test and in the simulator with the reference job
   numbered N10, N20, ... (followed by `Ln:` from its first cut on). Not tried on FluidNC:
   it needs `use_line_numbers: true` in the config and N words in the files, which the
   post-processor doesn't write today. Found: with an N on every line the library found no
   operations (`structure`), so "op N of M" was empty for such a file (Jeffrey keeps line
   numbers off); fixed in CNC-Tools 0.7.0-build.116 (D75 there); (4) the download offer during a cut (D72): done as D94 after Jeffrey's
   answers (button then confirm; the working folder's copy used when its size matches; the
   running file becomes the chosen job). Checked in the simulator with a job started from
   the fake's console: the offer, the confirm naming the file it replaces, the download and
   the preview following; the copy used with no download; a slowed download's progress; a
   404's reason beside the button. Not on the device: a download of the reference job during
   a real cut is the open question D72 names.
   Open: the axis rates line ([11 §5](11-preview.md#5-the-info-line-and-the-time-estimate))
   on the real machine; Jeffrey sends it when he can.
4. The machine picker (D57) stays as a feature (D124).
5. Checked on the device 2026-11-18 (Jeffrey): a Controller SD file downloads during a cut
   (FluidNC serves `/sd/` through WebDAV, which ignores `$HTTP/BlockDuringMotion`; the
   setting is On), and STOP during a jog works. Loss of WiFi is not tested and left until it
   shows up as a bug.

How this session worked: topic branches merged locally into `lrt/main` with a merge commit
and deleted; `sim:` commits kept separate from new code; every change built for the
simulator and the firmware, run in the simulator (scripted clicks and screenshots), and the
screen reviewed by Jeffrey from screenshots before flashing.

### Working notes for the simulator

- Firmware builds on this PC depend on `%USERPROFILE%\.platformio\penv` holding `pioarduino`
  6.2.0. If that folder is ever recreated (Python upgrade, deleted cache) the build fails
  with "not compatible with PlatformIO Core v6.2.0-post.1"; fix it with
  `%USERPROFILE%\.platformio\penv\Scripts\python -m pip install pioarduino==6.2.0`
  ([09 §7](09-git-workflow.md#7-ci)).
- MSYS2 is installed at `C:\msys64` (UCRT64 gcc, SDL2, cmake, ninja). `pio` is not on
  PATH; use `%USERPROFILE%\.platformio\penv\Scripts\pio.exe`.
- To skip the Add Machine dialog in a fresh `--data` folder, put a
  `fluidtouch_settings.json` in its `sd/` folder (auto-import on first boot).
  `connection_type` 1 is WiFi (0 is UART). The import restarts the simulator, which drops
  the `--script` and leaves a second simulator process running; close it before
  rebuilding or the link step fails with "Permission denied".
- The classic UI stops reconnecting after a drop; the dialog's Connect button reconnects.
- The scenario scripts used this session (connect, alarm, drop, reconnect; a job with a
  forced drop; an address that does not answer) were temporary files and are not in the
  repo. `sim/tools/smoke_test.sh` shows the pattern: `--data <folder>`, `--script`, and
  `SDL_VIDEODRIVER=dummy SDL_RENDER_DRIVER=software` for no window. An address such as
  `10.255.255.1` as the machine URL gives a connection attempt that hangs.
- The simulator starts in the new UI. Type `$sim/alarm=1` and the like into the fake
  FluidNC's own console; the new UI has no terminal yet.
- Click positions in scripts are screen coordinates: content y + 56 (the tab row).
  `press x y` repeated, then `release`, drags (used for the joystick).
- To see what a press redraws, a temporary `LV_EVENT_INVALIDATE_AREA` callback on the
  display that prints each area works well; remove it before committing.
- On the PC, `sim/build` builds from Git Bash with `export PATH="/c/msys64/ucrt64/bin:$PATH";
  cmake --build sim/build`; `sim/build.ps1` stops on a harmless CMake "GLOB mismatch" line.
- The device can talk to the fake FluidNC: run it on the PC (port 81, allow Python through
  the firewall) and make it the first machine in the classic list (Move Up); the new UI
  only uses the first one.
- Scripted runs: start the fake with a timed stdin, e.g.
  `( sleep 10; echo '$sim/alarm=1'; sleep 30 ) | python sim/tools/fake_fluidnc.py --port 81`,
  and the simulator with `--script`. The Windows Store Python runs as `python3.10.exe`;
  look for that name when a stale fake still holds the port.

## 3. People, places, files

| What | Where |
|------|-------|
| This repo | `D:\Source Code\Repos\FluidTouch` (origin: `github.com/RainyDayHiker/FluidTouch`) |
| Upstream | `github.com/jeyeager65/FluidTouch` (remote `upstream`) |
| CNC-Tools (G-code Editor, TypeScript core and its specs) | `D:\Source Code\Repos\CNC-Tools\gcode-editor` |
| Reference job (789 KB, 14,189 lines, ~75% arcs) | `%OneDrive%\Hobbies\CNC\Spoilboard\Spoilboard_DogHoles.gcode` |
| Laser macro in use today | `%OneDrive%\Hobbies\CNC\Config\FluidTouch\macros\laser_offset.gcode` (`G91`, `G0 X33.6 Y-28.2`, `G90`) |
| Post-processor that writes the jobs | `%APPDATA%\FreeCAD\v1-1\Macro\lowrider_post.py` |
| Hardware | CrowPanel 7" Advance v1.4 with SD card; LowRider v4; FluidNC 4.x on home WiFi; an always-on PC syncing OneDrive |

How Jeffrey works a session: power on, home all, zero all, add stock, jog to the start
point (using the laser crosshair), start the job. Jobs zero themselves again at the start
and pause with `M0 (MSG ...)` for bit insertion, probing and tool changes.

## 4. Findings from reading the code (verify line numbers; they drift)

**FluidTouch**

- Version 1.1.0; LVGL 9.5.0, LovyanGFX 1.2.29, ArduinoWebsockets 0.5.4, ArduinoJson 7.4.3;
  pioarduino platform 55.03.312-1.
- `custom_sdkconfig = CONFIG_SPIRAM_XIP_FROM_PSRAM=y` (code runs from PSRAM; fixes display
  flicker). Flash access still makes the panel flicker (D44).
- `include/lv_conf.h`: `LV_MEM_SIZE` 1 MB, `LV_USE_CANVAS 1`, 16-bit colour, no vector graphics.
- `src/network/fluidnc_client.cpp` called into the UI directly in six places (connection
  popups, probe result). Replaced by `FluidNCClientListener` in M1. The header still
  includes `ui/machine_config.h`.
- Job progress: status field `SD:<percent>,<filename>` parsed around line 1121 into
  `FluidNCStatus.is_sd_printing / sd_percent / sd_filename`. No line number is reported
  (FluidNC sends `|Ln:` only with `use_line_numbers` on and N words in the file; the parser
  ignores it; Q22).
- `FluidNCStatus::isIdle()` treats a running file as busy even when FluidNC reports Idle
  during a `G4` dwell. Keep that.
- File list: `$Files/ListGcode=<path>` (JSON reply). Run: `$SD/Run=<path>` /
  `$LocalFS/Run=<path>`. Macros: `$SD/Run=/sd/fluidtouch/macros/<file>`.
- Upload: `src/ui/upload_manager.cpp`, HTTP multipart POST to `/upload` (SD) or `/files`
  (flash), in a FreeRTOS task on core 0 with a polled state struct. Create-dir via
  `?action=createdir`. There is no download code.
- UI classes are static, one per tab; big files: `ui_tab_files.cpp` 101 KB,
  `ui_common.cpp` 83 KB, `ui_tab_status.cpp` 79 KB, `ui_machine_select.cpp` 63 KB.
- Simulator compiles the real `src/ui`, `main.cpp` and `fluidnc_client.cpp` against shims in
  `sim/`; `sim/tools/fake_fluidnc.py` handles status, `$G`, jog, home, zero, overrides,
  hold/resume, file listing. It does **not** run jobs or serve HTTP.
- `.github/workflows/` has `build-firmware.yml` (tags `v*.*.*`: release and web installer)
  and `build-branch-preview.yml` (feature/fix/dev branches: preview on gh-pages). See §1.

**CNC-Tools `gcode-editor/packages/core/src`** (what `lib/gcode` ports)

`parse/tokenizer.ts`, `parse/vocabulary.ts`, `num/fixed.ts`, `sim/simulator.ts`,
`sim/arc.ts`, `ops/classify.ts`, `ops/rotate90.ts` (rotate and flip share it),
`ops/flip.ts`, `ops/stock.ts`, `ops/fixed-moves.ts`, `ops/structure.ts`,
`ops/outline-check.ts`. Tests and fixtures are in `packages/core/test`. A translate/move
operation does not exist there yet.

## 5. Not verified

- That FluidNC serves SD files at `http://<address>/sd/<path>` (spike S1). Only indirect
  evidence was found.
- Free PSRAM and canvas drawing speed on the device (S2).
- OneDrive sign-in from the ESP32. Microsoft documents the device authorization grant as
  working with personal accounts; nothing was tried (S5).

## 6. Planning artefacts outside the repo

An overview document ("LowRider Touch Controller: Recommendation, Specs and Build Plan")
exists in Jeffrey's Claude project "CNC Stuff". It predates several decisions; this folder
is the current source.

## 7. Keeping this file useful

Update §1 and §2 at the end of each working session (what was finished, what is next,
anything surprising). Move verified items out of §5 into the relevant spec.
