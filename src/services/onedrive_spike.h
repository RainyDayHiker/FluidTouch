#pragma once

#include <stddef.h>

// Spike S5 (specs/06-test-and-spikes.md, S5 procedure; D115, D116): is OneDrive sign-in and
// download practical on the ESP32-S3? Signs in with the device authorization grant, lists the
// app folder, downloads the largest file in it to the display SD, and notes times and memory.
// Throwaway code: removed when the inbox is built (M9). Device only; the simulator has no HTTPS.
namespace OneDriveSpike {

const int LINE_TEXT = 100;  // a log line, with its terminating zero

const char *const CLIENT_ID_PATH = "/lrt/s5-client-id.txt";
const char *const DOWNLOAD_PATH = "/lrt/s5-download.gcode";
const char *const RESULT_PATH = "/lrt/s5-result.txt";

// Why Start can't be pressed now, or nullptr
const char *reason();
bool start();
void cancel();
bool running();
// Clears the kept refresh token, so the next Start asks for a code
void forget();
bool signedIn();

// The log, appended to by the test while it runs
int lineCount();
const char *line(int i);

// The code to enter on a phone, while the test waits for it
bool codeShown();
const char *userCode();
const char *verifyUri();

}  // namespace OneDriveSpike
