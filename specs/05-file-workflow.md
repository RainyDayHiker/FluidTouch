# 05 — File workflow

## 1. The problem

Files are prepared on a PC, often when the machine is off and often away from the workshop.
Today, getting a file onto FluidNC's SD card needs the PC and the machine on at the same
time. The goal (G9): save the file somewhere while preparing it, and later pick it up from
the display in the workshop with no PC present.

## 2. Model

The display, not FluidNC, is the place a file lands first:

```
inbox ──fetch──> display SD (/lrt/work) ──preview / transform──> upload ──> FluidNC SD ──> run
FluidNC SD ──fetch──┘                                    (only this step needs the machine on)
display SD ─────────┘
```

A **file source** is anything that can list files and fetch one. Three are planned:

| Source | List | Fetch | Needs |
|--------|------|-------|-------|
| Controller SD | `$Files/ListGcode` (as now) | HTTP GET `http://<address>/sd/<path>` (works, also during a job, S1) | Machine on |
| Display SD | Local | Local | Card carried from the PC |
| Inbox | See §3 | See §3 | See §3 |

**Fetching a Controller SD file for the preview (M5, D72).** The file is downloaded into the
working folder when it is chosen on Job, before any job starts, and Run uses that copy
(matched by name and size). If a job is running and Run has no preview of it (the display
restarted, the UI was switched, or the job was started from FluidNC's web UI), Run first asks
the controller for the file's size (a listing of its folder, `$Files/ListGcode`; the `SD:`
field gives the path). If the working folder still holds that name at that size (left from
before a restart or a UI switch) and no other file is chosen on Job, that copy is analysed
without asking and without a download (D94). Otherwise Run's left side (the file name and
current message, as before M5) gets a "Download preview" button at the bottom. It opens a
confirm, since reading the card during a cut takes controller time that FluidNC's own
comments say motion may need:

> "Download <name> (<size>) now, while the machine is cutting?
>
> The controller reads its SD card for the download as well as for the job.
>
> It replaces <other> as the chosen job." [Download] [Not now]

The size is left out when the listing didn't give it; the last sentence is there only when
another file is chosen on Job. (The earlier "It worked on a small file; a large one has not
been tried." went once a download during a real cut was seen not to disturb the motion,
2026-11-26.)

**The size unchecked (D98).** The controller may refuse the listing during a cut (the reply
an `error:` line). Then a copy of that name in the working folder can't be matched by size,
so the operator judges it: beside the button, "The controller didn't give the size (<the
controller's reply>). A copy from before is on the display." (the second sentence only when
there is one); the button reads "Load preview", and its confirm is

> "The display has a copy of <name> from before (<its size>). The controller didn't give the
> file's size (<reply>), so it can't be checked that the copy is the same file.
>
> Use the copy, or download the file now, while the machine is cutting?" [Use the copy]
> [Download] [Not now]

with the replacing sentence as above. Use the copy analyses it with no download. Without a
copy of that name the offer is the download alone, with the reason beside the button.

Either way the running file becomes the chosen job (there is room for one preview). While it downloads and is analysed, the button's place shows
"Downloading the preview: N%", then "Analysing the preview: N%"; then Run shows the preview.
A failure brings the button back with the reason beside it. "Not now" closes the confirm; the
button stays until the job ends. No confirm when no job is running.

## 3. Inbox options

### A. PC folder server

A small program on a PC serves one folder, read-only, over HTTP on the home network:
`GET /list` returns names, sizes and dates as JSON; `GET /file/<name>` returns a file. The
display lists and pulls on demand, so there is no sync delay: what is in the folder when you
tap Refresh is what you see. If the folder is inside OneDrive, files saved from any PC
appear there once OneDrive has synced that PC.

- Work: a script of well under 100 lines (Python or PowerShell) started at logon, a
  firewall rule, and a fixed name or address for the PC. About 150 lines on the display.
- Limit: the PC must be on, awake and at home when you are in the workshop. That suits an
  always-on desktop. It does not suit a laptop that is asleep or elsewhere.

Plain Windows folder sharing (SMB) is not proposed: it needs an SMB client on the ESP32,
and I don't know of a maintained one (not researched in depth).

### B. OneDrive directly

The display signs in to OneDrive once (a code and QR shown on screen, approved on your
phone), then lists and downloads from one chosen OneDrive folder over HTTPS.

- Meets the goal with no PC on at all.
- Work: a one-time app registration with Microsoft, token storage and refresh on the
  device, HTTPS downloads. Needs internet in the workshop.
- Access (D115): only the app's own folder, `OneDrive\Apps\<app name>` (the name given at
  registration), which is the inbox, flat. Permissions `Files.ReadWrite.AppFolder` and
  `offline_access`; nothing else in the OneDrive is visible to the display.
- Requests: sign-in with the device authorization grant at
  `login.microsoftonline.com/consumers`; the list is
  `GET graph.microsoft.com/v1.0/me/drive/special/approot/children`; each file comes with a
  short-lived `@microsoft.graph.downloadUrl` that is fetched with no token.
- Verified on this hardware by spike S5 (D118), with mbedTLS's buffers in PSRAM (D117). The
  display flickers while a file downloads (Q28).

### C. Display SD card

Works from the first build, no network. Copy files to the card at the PC.

## 4. Decision

OneDrive directly (option B) is the preferred inbox (D17). An always-on PC that syncs
OneDrive exists, so option A is the fallback if spike S5 shows B is not practical. S5 passed
(D118): B it is.

1. M3: file-source interface with Controller SD and Display SD, in Job's file picker ([03 §3](03-screens.md#3-job)).
2. M1: spike S5, so the answer is known early.
3. M9: build B, or A if S5 fails. The source interface is the same either way.

## 5. On the controller

- Generated (new jobs, [10](10-new-jobs.md)), transformed and uploaded jobs go to `/sd/fluidtouch/uploads/`, the folder the classic UI's
  upload already uses (D53).
- Uploading a name that exists overwrites it after a confirm.
- Uploads are limited to 10 MB (classic's `UploadManager`, D66); S4 measured 5 MB in 40 s
  and 9.5 MB in 65 s.
- **Q6** Should the display offer to delete old uploaded jobs, e.g. keep the newest 20?

## 6. PC side

The G-code Editor gains "Save to CNC inbox" (D120): it saves a copy into the PC's synced
OneDrive folder, `OneDrive\Apps\LowRider Touch`, remembering that folder, and the OneDrive
client on the PC uploads it. No Microsoft sign-in in the editor. Built in CNC-Tools.

## 7. The OneDrive inbox (M9, D119)

**The card.** Job's picker gets a fourth card: Controller SD | Display SD | **OneDrive** |
New job. It reopens on whatever was used last, OneDrive included (D114).

**Signed out.** The card shows, in place of the list, "Sign in to OneDrive to see the files
saved to `OneDrive\Apps\LowRider Touch`." and a Sign in button. Sign in asks Microsoft for a
code and shows it as in S5: the address, the code in large type and a QR code of the address,
with Cancel; the display waits for the code to be entered on a phone, then lists the folder.
The refresh token is kept in NVS; a sign-in lasts while the display is used at least every
90 days or so (Microsoft's rule, Q2).

**The list.** Files in the app folder, **newest first** (not A to Z as the cards, D49), each
with its size and how long ago it was saved: "5 min ago", "3 h ago", "2 days ago". The age is
counted from the time in Microsoft's reply (its `Date` header), so the display needs no clock
or time zone. Only G-code files are listed (the Display SD card's extensions: `.gcode`, `.gc`,
`.nc`, `.ngc`, `.tap`); folders are not shown (flat, D115). The list is fetched each time the
card is shown, with "Loading the list..." meanwhile; the access token is kept for its hour, so
only the first fetch after that also refreshes it.

**Choosing a file** downloads it into the working folder, as a Controller SD file is (D72):
"Downloading <name>: N%" in the file line, then the preview. The file line then reads
`<size>     OneDrive`. Use this job uploads it to the controller as usual. A file chosen
again is downloaded again (OneDrive may hold a newer one of the same name).

**Delete** (trash) asks "Delete <name> from OneDrive?" (D50) and deletes it in the app
folder (it goes to OneDrive's recycle bin). Nothing is moved or deleted automatically.

**While a job runs** the card behaves as the others: listing and choosing work (the next job
can be lined up during a cut), delete is not offered.

**Errors**, in place of the list: no WiFi ("The display isn't on WiFi."), no internet or
Microsoft not answering ("OneDrive didn't answer: <reason>."), the sign-in refused or expired
(back to Sign in, with "The sign-in has expired. Sign in again."). A download that fails
leaves the earlier choice as it was and says why.

**Settings.** A OneDrive section on Settings > Tools: "Signed in" or "Not signed in", and
Sign out (clears the refresh token; the card then shows Sign in). The S5 test button goes.

**Flicker** while a file downloads (Q28): accepted for now; looked at again once the inbox
runs on the real screens.

**Memory.** mbedTLS from PSRAM (D117); internal RAM dips by about 20 KB during a download
(S5). One connection is opened per request, as in S5; keeping one open is an optimisation for
later (each opening costs 1.4 to 2.2 s).

**How it is built.** `OneDriveService` (sign-in, list, download, delete, on a worker task
started for each request, so its 12 KB stack is internal RAM only while it runs) over
`OneDriveHttp` (one request: ESP-IDF's HTTP client on the device). The downloaded file goes
to `/lrt/onedrive.tmp`, then, once the preview, a transform, the outline and an upload have
let go of the working folder, into `/lrt/work/<name>` and `JobService::chooseNew(..., "OneDrive")`,
as a new job does (10 §5). The access token lives in PSRAM only; the refresh token in NVS
(`lrt-onedrive`), written from the main loop. The file's download address comes from a
`GET /me/drive/items/<id>` just before the download (the list keeps only the ids). The age
counts from the list reply's `Date` header. The app registration's client ID is built in
(`LRT_ONEDRIVE_CLIENT_ID` in `onedrive_service.cpp`, the "LowRider Touch" registration;
a public client's ID is not a secret); without one the card says so.

**In the simulator** (no HTTPS) `OneDriveHttp` is a fake that answers like Microsoft and
Graph from `/_onedrive` on the simulated display SD (`src/services/onedrive_http_sim.cpp`):
files there are the app folder; `_offline`, `_expired` and `_slow` in it make every request
fail, the refresh token be refused, or downloads slow. The code is "entered" on the third poll.

### State (2026-12-05)

**Checked on the device** (2026-12-05, Jeffrey, client ID built in): sign-in from the card, the
list and its ages, a file chosen (download, preview, Use this job), the kept sign-in after a
restart, delete (into OneDrive's recycle bin), Sign out in Settings: all worked. The display
flickers a little during sign-in and a lot during a download; some flicker in normal use too,
not known whether worse than before. Left for later (Q28 has what to try).

Before that, checked in the simulator with the fake:

- Signed out: the text and Sign in; the code panel (address, code, QR code) with Cancel; Cancel
  back to Sign in with no message; after the code, the list.
- The list newest first with ages (5 min, 3 h, 4 days ago); `readme.txt` and a subfolder left out.
- A file chosen: "Downloading from OneDrive: N%" in the file line, then `769 KB  OneDrive` and the
  preview. Use this job uploaded it to the fake controller, byte-identical, and Run showed START.
- After a restart, the kept sign-in: the list with no code.
- Delete: "Delete surface-keepz.nc from OneDrive?", gone from the folder and the list.
- `_offline`: "OneDrive didn't answer: ..." and Try again. `_expired`: "The sign-in has expired.
  Sign in again." and Sign in.
- Settings > Tools > OneDrive: "Signed in: files from OneDrive\Apps\LowRider Touch.", Sign out,
  then "Not signed in..." and the card back to Sign in.
- During a job (the fake running): no trash buttons; a file chosen downloaded and became the
  chosen job with its preview; Use this job greyed.
- Seen once and not again in five runs: the simulator crashed on exit (after the script ended)
  in a run with an upload and a download. Not found.
