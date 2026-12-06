# LowRider Touch user guide

LowRider Touch is a version of FluidTouch for a LowRider CNC running FluidNC. It runs on the
Elecrow CrowPanel 7" Advance. Its screens follow the order of a cutting session:

1. **Setup**: home, zero, jog to the start.
2. **Job**: choose a file, check its preview, rotate or flip it if needed.
3. **Run**: start, follow and finish the cut.

Macros and Settings are on their own tabs. FluidTouch's original interface (the *classic UI*)
is still there, one restart away (see [Switching to the classic UI](#switching-to-the-classic-ui)).

The pictures in this guide were taken in the desktop simulator, connected to a pretend
controller, so names and numbers are examples.

## Contents

- [Installing](#installing)
- [First start](#first-start)
- [The frame: tabs and status bar](#the-frame-tabs-and-status-bar)
- [Setup](#setup)
- [Job](#job)
- [Run](#run)
- [Macros](#macros)
- [Settings](#settings)
- [The OneDrive inbox](#the-onedrive-inbox)
- [Backing up the settings](#backing-up-the-settings)
- [Switching to the classic UI](#switching-to-the-classic-ui)
- [When something goes wrong](#when-something-goes-wrong)

## Installing

The firmware is built from this repository with PlatformIO, for the CrowPanel Advance v1.3,
v1.4 and v1.5:

```
pio run -e elecrow-crowpanel-7-advance-v13 -t upload
```

[development.md](development.md) explains how to set up PlatformIO. Put an SD card (FAT32)
in the display. LowRider Touch keeps its working files there, in a folder called `lrt`.

## First start

The display shows a splash screen for two seconds, with the version, then opens on Setup.
Tap the splash to skip it.

The first time, no machine is set up, and the bar at the bottom says "No machine is set up.
Add one (WiFi) in Settings." Its **Settings** button opens **Settings > Machine**. Fill in:

- **Name**: any name, used in messages ("No answer from LowRider").
- **WiFi network** and **WiFi password**: the network that the controller is on.
- **FluidNC address**: the controller's IP address or host name, such as `192.168.1.50` or
  `fluidnc.local`.
- **Port**: normally 80.

Settings are saved when you leave the Settings tab. The display then joins the WiFi network
and connects to FluidNC. The WiFi icon at the bottom right turns green, and the state shows
IDLE (or ALARM, which is normal after the controller starts).

If you have a settings backup on the display's SD card, use **Settings > Tools > Restore**
instead (see [Backing up the settings](#backing-up-the-settings)).

![Settings > Machine](images/lrt/settings.png)

## The frame: tabs and status bar

The five tabs are along the top: **Setup**, **Job**, **Run**, **Macros**, **Settings**. A dot
on Run means a job is running.

The bar along the bottom is always visible:

- **State** on the left: IDLE, RUN, HOLD, JOG, HOME, ALARM or OFFLINE, colour-coded.
- **Positions**: work position (W) and machine position (M) for X, Y and Z.
- **Message**: the last message from FluidNC. The display's own notices ("Wait for the
  jog to finish.") show here in amber for a few seconds.
- **WiFi** and, if a battery gauge is fitted, the **battery** level.
- **STOP**: always there. It cancels a jog, or holds the machine (feed hold). While a job
  runs it reads **ABORT** and ends the job (see [Run](#run)).

The bar is replaced by a banner when:

- **The controller is in alarm**: the alarm text and **Unlock**.
- **The connection is lost**: what the display is doing about it ("No answer from
  LowRider. Next attempt in 5 s."). It retries on its own for a while; **Reconnect** tries
  at once. If a job was running, the banner adds "The job continues on the controller."

## Setup

![Setup](images/lrt/setup.png)

Setup has everything for getting the machine ready, laid out left to right in the order you
use it.

**Top row**:

- **Home All**, **Home Z** and **Home XY** (green) home the machine.
- **Zero All**, **Zero Z** and **Zero XY** (amber) set the work zero at the current
  position. Zero All is the everyday one.
- **Unlock** clears an alarm.
- **Reset** sends a soft reset to the controller.

**Jogging XY**:

- Choose the step on the left (100, 50, 10, 1 or 0.1 mm). Each press of an arrow moves one
  step. The diagonals move in X and Y together.
- Presses queue up: five presses at 100 mm move 500 mm. **STOP** cancels them all.
- The number in the middle is the XY jog feed, which is set in Settings.
- The button under the steps switches between the arrows and a **joystick**. With the
  joystick, the machine moves while you hold the knob, faster the further the knob is from
  the centre.

**Jogging Z**: Z+ and Z- move one step from the column to their right.

**Right-hand column**:

- **Limits** and **Probe**: dots that light up while a limit switch or the probe is active.
- **Laser to bit** (crosshair > end mill) moves the bit to where the laser crosshair was
  pointing. **Bit to laser** moves it back. Set the offset in Settings > Jog & Probe.
- **Probe Z** opens a panel that probes down, backs off, and reports where it touched. It
  doesn't set zero; jobs that need a probed zero probe for themselves.

Buttons are greyed out while they can't be used: everything when offline, all but homing
and Unlock in an alarm, and all but Unlock and Reset while a job runs. If a press can't be
sent at that moment, for example during homing, the status bar says why.

## Job

![Job with a preview](images/lrt/job.png)

The top line shows the chosen file, with its size, where it is, and its folder. Tap it, or
**Change**, to open the file picker.

### Choosing a file

![The file picker](images/lrt/picker.png)

The picker has four cards:

- **Controller SD**: the files on FluidNC's SD card.
- **Display SD**: G-code files on the display's own SD card (`.gcode`, `.gc`, `.nc`,
  `.ngc`, `.tap`).
- **OneDrive**: files saved from your PC (see [The OneDrive inbox](#the-onedrive-inbox)).
- **New job**: make a job on the display (see [New jobs](#new-jobs)).

Folders are listed first, then files, A to Z. To open a folder, tap it; the up arrow goes
back. Tap a file to choose it. The trash button deletes a file, after asking. You can't
delete files while a job runs. The **X** closes the picker without changing the choice.

### The preview

Once a file is chosen, the display loads and analyses it. A file on the controller is first
downloaded to the display. The preview is a top view:

- Cuts are coloured by depth; rapid moves are thin and dim.
- The dashed box is the stock. The orange circle is the job's zero.
- **Double-tap** to zoom in, **drag** to move around when zoomed in, and **Fit** to see the
  whole job again.

Under the preview is the **info line**: the job's size, the Z range, the tools, the number
of operations, and an estimate of the running time. Warnings about the file go on the line
under it.

### Rotating and flipping

The buttons right of the preview change the job before it is cut:

- **Rot L** / **Rot R** rotate it 90 degrees.
- **Flip H** / **Flip V** mirror it.
- **Undo** steps back one change, down to the original file (up to 8 changes).

Your original file is never changed. Each change is a new copy on the display's SD card.

If a change can't be done exactly (for example, the file uses a command the transform
doesn't understand), the display lists the lines and reasons, and nothing changes. If it
can be done with assumptions, it lists them for you to confirm once per job.

Flipping turns climb cuts into conventional cuts and the other way round. The display
asks you to confirm this every time, with **Flip only**. (The G-code Editor's "Flip and reverse
cuts", which puts the cutting direction back, isn't on the display.)

### Checking the outline

![The outline view](images/lrt/outline.png)

**Outline** shows the outer edges of the parts over the dimmed job: one loop around each
separate part. **Run outline** sends a file that traces those loops with the bit raised,
so you can see that the job fits on the stock before cutting. When the outline check
finishes, the real job is still chosen, and Run offers to use it. Tap **Outline** again to
go back to the preview.

### Use this job

**Use this job** gets the job ready to run and opens Run:

- A file already on the controller is simply chosen.
- Any other file is uploaded to the controller's `/fluidtouch/uploads/` folder first, with
  a progress bar and Cancel. A rotated or flipped job is uploaded under a name that says
  what was done, such as `name.r90.gcode` or `name.fh.gcode`. If a file of that name is
  already there, the display asks before replacing it.

### New jobs

![New Surfacing Job](images/lrt/newjob-form.png)

The **New job** card makes simple jobs on the display. Today it has **Surfacing**: fill in the
width, height and depth (and optionally the probe point), and the summary shows the passes,
the length of cutting and the time. Values in red need fixing first. **Stepover and feeds**
opens the advanced values. **Defaults** puts them all back. **Create** writes the job and
shows its preview on Job. The values you used are remembered for next time.

## Run

![Ready to start](images/lrt/run-start.png)

Run shows the job's preview on the left and the controls on the right. After **Use this
job**, the panel shows a large **START**.

![A job running](images/lrt/run.png)

While the job runs, the panel shows:

- The operation the tool is in ("op 5 of 90") and that operation's time left.
- A progress bar, the elapsed time, the time left for the whole job, and the feed.
- **Feed override**: -10, 100 and +10 change it in 10% steps, from 10 to 200%.
- **PAUSE**, which becomes **RESUME**.

The cut so far is drawn in green, with a red cross at the tool. The status bar shows the
message for the operation at the tool.

To end a job early, press **ABORT** in the status bar (it is STOP's place). The controller
is then in alarm; Unlock in the banner clears it.

### Prompts

![A prompt](images/lrt/run-prompt.png)

When the job stops for you, for example to change the bit or attach the probe, its message
is shown in large type under "Waiting for you", with a large **CONTINUE**. Do what it says,
then press CONTINUE.

### When the job ends

The panel shows the result and the total time, with **Run again** and **Back to Setup**.

A job started somewhere else (the classic UI or FluidNC's web page) also shows on Run. If
the display has no copy of the file, it offers to download it for the preview.

## Macros

![Macros](images/lrt/macros.png)

Twelve buttons, each running a macro with one tap. The machine has to be idle, with no job
running. A macro is either:

- a **file** in the controller's `/fluidtouch/macros/` folder (the same folder the classic
  UI uses), or
- a **command** such as `$H` or `G0 X0 Y0`.

While a macro runs, the strip at the top shows its name, the controller's last message, a
progress bar (for a file), and **Stop**. **Resume** appears if the macro pauses.

**Edit** shows all twelve slots. Tap one to set its name, choose File or Command, pick a
colour, or move it left or right. **Clear** empties a slot. **Done** saves the list.

## Settings

The buttons on the left choose a page. Changes are saved when you leave the Settings tab.
To change a number, tap it and type the new value. A value out of range is refused, and
the allowed range is shown in red.

- **Machine**: up to four machines, the buttons at the top (shared with the classic UI's
  four machine slots). Tap one to use it, or an empty one to add a machine. Below them, the
  chosen machine's connection: name, WiFi, password, FluidNC address, port. Greyed out
  while a job runs.
- **Jog & Probe**:
  - the XY and Z steps that Setup starts with;
  - the jog feeds and the joystick's top speed;
  - the probe's feed, maximum distance and back-off;
  - the laser offset (crosshair to bit, in X and Y).
- **Display**: brightness, and when to dim, switch off the screen, and go into deep sleep.
  Also **Rotate 180**, which takes effect after a restart.
- **Tools**:
  - **Terminal**: sends one command to FluidNC and shows the replies.
  - **OneDrive**: whether the display is signed in, with **Sign out**.
  - **Settings backup** (see [Backing up the settings](#backing-up-the-settings)).
  - **Restart into classic UI** and **Restart**.
  - **Development**, closed until you tap it: **Position log** (records every job's
    positions to the display's SD card) and **Library tests** (checks that the G-code
    library works correctly on this display). You won't need these in normal use.
  - **About**: the version, the connection and the memory.

## The OneDrive inbox

![The OneDrive card](images/lrt/onedrive.png)

The OneDrive card lists G-code files saved to your OneDrive, in the folder
`OneDrive\Apps\LowRider Touch`. Save a job there on your PC, and it is waiting on the
display when you get to the workshop. You don't need the PC there.

**Signing in, once.** On the OneDrive card, tap **Sign in**. The display shows a web
address, a code and a QR code. On your phone, open the address (or scan the code), type the
code, and sign in with your Microsoft account. The display then lists the folder. It stays
signed in as long as it is used at least every 90 days or so.

**Using it.**

- The newest files are at the top, each with its size and how long ago it was saved.
- Tap a file to download it to the display. It then becomes the chosen job, with its
  preview, as a file from the display's SD card would.
- The trash button deletes the file from OneDrive (it goes to OneDrive's recycle bin).

You can sign out in **Settings > Tools > OneDrive**.

The display may flicker while it downloads a file. That is known and harmless.

## Backing up the settings

![Settings > Tools](images/lrt/tools.png)

**Settings > Tools > Settings backup** saves every setting LowRider Touch uses to one file
on the display's SD card, `/lrt/settings.json`:

- the machine;
- jog and probe;
- the laser offset;
- display;
- the position log switch;
- the macros.

The file doesn't hold the **WiFi password** or the **OneDrive sign-in**.

- **Back up** writes the file. If there is one already, it asks before replacing it.
- **Restore** reads the file back and restarts the display. If the WiFi network in the backup
  is different from the one stored now, the password isn't kept. Type it in Settings >
  Machine after the restart; the confirm message says when this applies.

The line under the buttons says what the file on the card holds, or why it can't be used.

Keep a copy of the file somewhere else too. If the display is ever erased or replaced,
put the file back on its SD card and tap Restore.

The classic UI has its own backup (classic Settings > Backup), which covers the classic UI's
settings.

## Switching to the classic UI

**Settings > Tools > Restart into classic UI** restarts in FluidTouch's original interface.
To come back, open the classic UI's System Options (tap the right end of its status bar)
and choose **Restart into new UI**. The display remembers which one you used last.

## When something goes wrong

| What you see | What to do |
|--------------|------------|
| "No machine is set up" banner | Settings > Machine: fill in the connection. |
| "No answer from ..." | Check that the controller is on and the address is right. Reconnect tries again at once. |
| ALARM banner | Read the alarm text. Home, or tap Unlock if the machine's position is still right. |
| A button does nothing | The status bar says why (for example "Wait for the jog to finish."). |
| The preview says why it is missing | Follow what it says. Large files take a few seconds to download and analyse. |
| OneDrive: "The sign-in has expired" | Sign in again from the OneDrive card. |
| Restore is greyed out | The line under it says why: no backup on the card, or a value in it that can't be used. |
