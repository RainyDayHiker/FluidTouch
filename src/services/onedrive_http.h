#pragma once

#include <FS.h>
#include <stddef.h>
#include <stdint.h>
#include <time.h>

// One HTTPS request for the OneDrive inbox (specs/05-file-workflow.md §7). On the device it is
// ESP-IDF's HTTP client with the certificate bundle, mbedTLS in PSRAM (D117), a new connection
// each time (S5). The simulator has no HTTPS: there it is a fake that answers like Microsoft's
// sign-in and Graph, from a folder on the simulated display SD (onedrive_http_sim.cpp).
namespace OneDriveHttp {

// A reply held in PSRAM, at most MAX bytes
struct Body {
    static const size_t MAX = 64 * 1024;
    char *data = nullptr;
    size_t len = 0;
    size_t cap = 0;
    bool append(const char *p, size_t n);
    void clear();
    ~Body() { clear(); }
};

struct Reply {
    int status = -1;   // the HTTP status, or -1 when there was none
    size_t bytes = 0;  // received
    time_t date = 0;   // the reply's Date header (UTC), 0 if none
    char error[96] = "";  // status -1: why
};

// Called as the reply comes in (into a sink); false cancels the request
typedef bool (*Progress)(size_t bytes, void *ctx);

// method: "GET", "POST" (with an application/x-www-form-urlencoded form) or "DELETE". The
// reply goes into body, or into sink when given. bearer: an access token, or nullptr.
Reply request(const char *method, const char *url, const char *form, const char *bearer, Body *body, File *sink,
              Progress progress = nullptr, void *ctx = nullptr);

// Seconds since 1970 (UTC) of a date and time in UTC
time_t utcSeconds(int y, int m, int d, int hh, int mm, int ss);

// The simulator's fake OneDrive: the folder that is the app folder
const char *const SIM_FOLDER = "/_onedrive";

}  // namespace OneDriveHttp
