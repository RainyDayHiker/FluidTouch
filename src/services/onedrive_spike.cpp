#include "services/onedrive_spike.h"

#include <Arduino.h>
#include <string.h>

// Spike S5 (D116). The log and the code are written by the task and read by the UI: a line is
// filled before the count that shows it goes up, the code before the flag that shows it.

namespace {

const int MAX_LINES = 60;
const int LINE_LEN = OneDriveSpike::LINE_TEXT;
char lines[MAX_LINES][LINE_LEN];
volatile int lines_n = 0;

char codeText[16] = "";
char uriText[64] = "";
volatile bool codeVisible = false;

volatile bool taskRunning = false;
volatile bool cancelRequested = false;

void logLine(const char *fmt, ...) {
    if (lines_n >= MAX_LINES) return;
    va_list args;
    va_start(args, fmt);
    vsnprintf(lines[lines_n], LINE_LEN, fmt, args);
    va_end(args);
    Serial.printf("[S5] %s\n", lines[lines_n]);
    lines_n = lines_n + 1;
}

}  // namespace

#ifdef FLUIDTOUCH_SIM

const char *OneDriveSpike::reason() { return "The simulator has no HTTPS: run spike S5 on the device."; }
bool OneDriveSpike::start() { return false; }
void OneDriveSpike::forget() {}
bool OneDriveSpike::signedIn() { return false; }

#else

#include "services/file_service.h"
#include "services/machine_service.h"
#include <ArduinoJson.h>
#include <Preferences.h>
#include <SD.h>
#include <WiFi.h>
#include <esp_crt_bundle.h>
#include <esp_heap_caps.h>
#include <esp_http_client.h>

namespace {

const char *const AUTHORITY = "https://login.microsoftonline.com/consumers/oauth2/v2.0";
const char *const SCOPE = "Files.ReadWrite.AppFolder offline_access";
const char *const LIST_URL = "https://graph.microsoft.com/v1.0/me/drive/special/approot/children";
const char *const PREFS = "lrt-s5";
const size_t BODY_MAX = 64 * 1024;
const size_t CHUNK = 4096;

// --- Memory ----------------------------------------------------------------------------------

size_t lowestFree = SIZE_MAX;
size_t lowestBlock = SIZE_MAX;
const char *lowestDuring = "";
const char *step = "";

size_t freeInternal() { return heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT); }
size_t blockInternal() { return heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT); }

void sample() {
    size_t f = freeInternal();
    size_t b = blockInternal();
    if (f < lowestFree) {
        lowestFree = f;
        lowestDuring = step;
    }
    if (b < lowestBlock) lowestBlock = b;
}

void logMemory(const char *when) {
    logLine("%s: RAM %u KB free (largest block %u KB), PSRAM %u KB", when, (unsigned)(freeInternal() / 1024),
            (unsigned)(blockInternal() / 1024), (unsigned)(ESP.getFreePsram() / 1024));
}

void *psAlloc(size_t n) { return heap_caps_malloc(n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT); }

char *psDup(const char *s) {
    if (!s) return nullptr;
    char *d = (char *)psAlloc(strlen(s) + 1);
    if (d) strcpy(d, s);
    return d;
}

// --- Requests --------------------------------------------------------------------------------

struct Body {
    char *data = nullptr;
    size_t len = 0;
    size_t cap = 0;
    void clear() {
        free(data);
        data = nullptr;
        len = cap = 0;
    }
    bool append(const char *p, size_t n) {
        if (len + n + 1 > cap) {
            size_t want = cap ? cap * 2 : 8192;
            while (want < len + n + 1) want *= 2;
            if (want > BODY_MAX + 1) return false;
            char *d = (char *)heap_caps_realloc(data, want, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
            if (!d) return false;
            data = d;
            cap = want;
        }
        memcpy(data + len, p, n);
        len += n;
        data[len] = 0;
        return true;
    }
};

struct Result {
    int status = -1;
    size_t bytes = 0;
    uint32_t ms = 0;
    uint32_t connectMs = 0;  // to the end of the TLS handshake and the request's headers
};

char *chunk = nullptr;

// One request with a fresh connection. The reply goes into body, or into sink when given.
Result request(const char *url, const char *form, const char *bearer, Body *body, File *sink) {
    Result r;
    uint32_t t0 = millis();
    esp_http_client_config_t cfg = {};
    cfg.url = url;
    cfg.method = form ? HTTP_METHOD_POST : HTTP_METHOD_GET;
    cfg.crt_bundle_attach = esp_crt_bundle_attach;
    cfg.timeout_ms = 20000;
    cfg.buffer_size = CHUNK;
    cfg.buffer_size_tx = CHUNK;
    cfg.disable_auto_redirect = true;
    esp_http_client_handle_t c = esp_http_client_init(&cfg);
    if (!c) {
        logLine("  The HTTP client could not start.");
        return r;
    }
    if (form) esp_http_client_set_header(c, "Content-Type", "application/x-www-form-urlencoded");
    char *auth = nullptr;
    if (bearer) {
        auth = (char *)psAlloc(strlen(bearer) + 8);
        if (auth) {
            strcpy(auth, "Bearer ");
            strcat(auth, bearer);
            esp_http_client_set_header(c, "Authorization", auth);
        }
    }
    int formLen = form ? strlen(form) : 0;
    esp_err_t err = esp_http_client_open(c, formLen);
    sample();
    if (err != ESP_OK) {
        int tlsCode = 0, tlsFlags = 0;
        esp_err_t tls = esp_http_client_get_and_clear_last_tls_error(c, &tlsCode, &tlsFlags);
        logLine("  Connection failed: %s; errno %d", esp_err_to_name(err), esp_http_client_get_errno(c));
        logLine("  TLS: %s, mbedTLS -0x%04X, certificate flags 0x%X", esp_err_to_name(tls), (unsigned)tlsCode,
                (unsigned)tlsFlags);
        logMemory("  At the failure");
    } else if (formLen && esp_http_client_write(c, form, formLen) != formLen) {
        logLine("  Sending the request failed.");
    } else {
        esp_http_client_fetch_headers(c);
        r.connectMs = millis() - t0;
        r.status = esp_http_client_get_status_code(c);
        sample();
        for (;;) {
            int n = esp_http_client_read(c, chunk, CHUNK);
            if (n < 0) {
                logLine("  Reading the reply failed after %u bytes.", (unsigned)r.bytes);
                r.status = -1;
                break;
            }
            if (n == 0) break;
            r.bytes += n;
            sample();
            if (sink) {
                if (sink->write((const uint8_t *)chunk, n) != (size_t)n) {
                    logLine("  Writing to the display SD failed.");
                    r.status = -1;
                    break;
                }
            } else if (body && !body->append(chunk, n)) {
                logLine("  The reply is larger than %u KB.", (unsigned)(BODY_MAX / 1024));
                r.status = -1;
                break;
            }
            if (cancelRequested) break;
        }
        if (r.status > 0 && !cancelRequested && !esp_http_client_is_complete_data_received(c)) {
            logLine("  The reply ended early (%u bytes).", (unsigned)r.bytes);
        }
    }
    esp_http_client_close(c);
    esp_http_client_cleanup(c);
    free(auth);
    r.ms = millis() - t0;
    return r;
}

// application/x-www-form-urlencoded, into a PSRAM buffer the caller frees
void encodeInto(char *&out, size_t &len, const char *key, const char *value) {
    size_t need = len + strlen(key) + 2 + strlen(value) * 3 + 1;
    char *d = (char *)heap_caps_realloc(out, need, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!d) return;
    out = d;
    if (len) out[len++] = '&';
    len += sprintf(out + len, "%s=", key);
    static const char hex[] = "0123456789ABCDEF";
    for (const unsigned char *p = (const unsigned char *)value; *p; p++) {
        if (isalnum(*p) || *p == '-' || *p == '_' || *p == '.' || *p == '~') {
            out[len++] = *p;
        } else {
            out[len++] = '%';
            out[len++] = hex[*p >> 4];
            out[len++] = hex[*p & 15];
        }
    }
    out[len] = 0;
}

struct Form {
    char *text = nullptr;
    size_t len = 0;
    Form &add(const char *k, const char *v) {
        encodeInto(text, len, k, v);
        return *this;
    }
    ~Form() { free(text); }
};

// --- The test --------------------------------------------------------------------------------

char clientId[64] = "";
char *accessToken = nullptr;

bool readClientId() {
    File f = SD.open(OneDriveSpike::CLIENT_ID_PATH, FILE_READ);
    if (!f) {
        logLine("No %s on the display SD: put the client ID in it.", OneDriveSpike::CLIENT_ID_PATH);
        return false;
    }
    size_t n = f.readBytes(clientId, sizeof(clientId) - 1);
    f.close();
    clientId[n] = 0;
    char *end = clientId + strlen(clientId);
    while (end > clientId && isspace((unsigned char)end[-1])) *--end = 0;
    if (strlen(clientId) < 30) {
        logLine("%s doesn't hold a client ID.", OneDriveSpike::CLIENT_ID_PATH);
        return false;
    }
    return true;
}

// The error of a failed token request, for the log
void logError(const char *what, const Result &r, const Body &b) {
    JsonDocument doc;
    const char *error = "";
    const char *description = "";
    if (b.data && deserializeJson(doc, b.data, b.len) == DeserializationError::Ok) {
        error = doc["error"] | "";
        description = doc["error_description"] | "";
    }
    logLine("%s failed: HTTP %d %s", what, r.status, error);
    if (description[0]) logLine("  %.90s", description);
}

// Keeps the tokens of a 200 reply; false if they aren't there
bool takeTokens(const Body &b) {
    JsonDocument doc;
    if (deserializeJson(doc, b.data, b.len) != DeserializationError::Ok) return false;
    const char *access = doc["access_token"] | "";
    const char *refresh = doc["refresh_token"] | "";
    if (!access[0]) return false;
    free(accessToken);
    accessToken = psDup(access);
    logLine("  Access token %u chars, expires in %d s; refresh token %u chars", (unsigned)strlen(access),
            (int)(doc["expires_in"] | 0), (unsigned)strlen(refresh));
    if (refresh[0]) {
        Preferences prefs;
        prefs.begin(PREFS, false);
        size_t put = prefs.putString("refresh", refresh);
        prefs.end();
        if (!put) logLine("  The refresh token could not be kept in NVS.");
    }
    return true;
}

bool refreshSignIn() {
    Preferences prefs;
    prefs.begin(PREFS, true);
    String kept = prefs.getString("refresh", "");
    prefs.end();
    if (!kept.length()) return false;
    step = "refresh";
    Form form;
    form.add("grant_type", "refresh_token").add("client_id", clientId).add("refresh_token", kept.c_str()).add("scope", SCOPE);
    char url[96];
    snprintf(url, sizeof(url), "%s/token", AUTHORITY);
    Body b;
    Result r = request(url, form.text, nullptr, &b, nullptr);
    if (r.status == 200 && takeTokens(b)) {
        logLine("Signed in with the kept token: %u ms (connect %u ms), %u B", (unsigned)r.ms, (unsigned)r.connectMs,
                (unsigned)r.bytes);
        b.clear();
        return true;
    }
    logError("Refresh", r, b);
    b.clear();
    return false;
}

bool deviceSignIn() {
    step = "devicecode";
    char url[96];
    snprintf(url, sizeof(url), "%s/devicecode", AUTHORITY);
    Form form;
    form.add("client_id", clientId).add("scope", SCOPE);
    Body b;
    Result r = request(url, form.text, nullptr, &b, nullptr);
    if (r.status != 200) {
        logError("Asking for a code", r, b);
        b.clear();
        return false;
    }
    char *deviceCode = nullptr;
    int interval = 5;
    uint32_t expiresMs = 900000;
    {
        JsonDocument doc;
        deserializeJson(doc, b.data, b.len);
        snprintf(codeText, sizeof(codeText), "%s", (const char *)(doc["user_code"] | ""));
        snprintf(uriText, sizeof(uriText), "%s", (const char *)(doc["verification_uri"] | ""));
        deviceCode = psDup(doc["device_code"] | "");
        interval = doc["interval"] | 5;
        expiresMs = (uint32_t)(doc["expires_in"] | 900) * 1000;
    }
    b.clear();
    logLine("Code requested: %u ms (connect %u ms), %u B", (unsigned)r.ms, (unsigned)r.connectMs, (unsigned)r.bytes);
    if (!deviceCode || !deviceCode[0] || !codeText[0]) {
        logLine("The reply had no code.");
        free(deviceCode);
        return false;
    }
    codeVisible = true;
    logLine("Enter %s at %s", codeText, uriText);

    step = "token polls";
    snprintf(url, sizeof(url), "%s/token", AUTHORITY);
    Form poll;
    poll.add("grant_type", "urn:ietf:params:oauth:grant-type:device_code").add("client_id", clientId).add("device_code", deviceCode);
    free(deviceCode);
    uint32_t started = millis();
    int polls = 0;
    uint32_t pollMs = 0;
    bool ok = false;
    while (!cancelRequested && millis() - started < expiresMs) {
        for (int i = 0; i < interval * 10 && !cancelRequested; i++) delay(100);
        if (cancelRequested) break;
        r = request(url, poll.text, nullptr, &b, nullptr);
        polls++;
        pollMs += r.ms;
        if (r.status == 200) {
            ok = takeTokens(b);
            break;
        }
        JsonDocument doc;
        const char *error = "";
        if (b.data && deserializeJson(doc, b.data, b.len) == DeserializationError::Ok) error = doc["error"] | "";
        if (strcmp(error, "authorization_pending") == 0) {
            b.clear();
            continue;
        }
        if (strcmp(error, "slow_down") == 0) {
            interval += 5;
            b.clear();
            continue;
        }
        logError("Waiting for the code", r, b);
        break;
    }
    b.clear();
    codeVisible = false;
    if (ok) {
        logLine("Signed in after %u s; %d polls, %u ms each on average", (unsigned)((millis() - started) / 1000), polls,
                (unsigned)(pollMs / (polls ? polls : 1)));
    } else if (!cancelRequested && millis() - started >= expiresMs) {
        logLine("The code expired.");
    }
    return ok;
}

struct Item {
    char name[96];
    int64_t size;
    char *url;
};

void listAndDownload() {
    step = "list";
    Body b;
    Result r = request(LIST_URL, nullptr, accessToken, &b, nullptr);
    if (r.status != 200) {
        logError("List", r, b);
        b.clear();
        return;
    }
    Item biggest = {"", -1, nullptr};
    int files = 0, folders = 0;
    {
        JsonDocument filter;
        filter["value"][0]["name"] = true;
        filter["value"][0]["size"] = true;
        filter["value"][0]["file"] = true;
        filter["value"][0]["@microsoft.graph.downloadUrl"] = true;
        JsonDocument doc;
        DeserializationError e = deserializeJson(doc, b.data, b.len, DeserializationOption::Filter(filter));
        if (e) {
            logLine("List: the reply could not be read (%s).", e.c_str());
            b.clear();
            return;
        }
        logLine("List: %u ms (connect %u ms), %u B", (unsigned)r.ms, (unsigned)r.connectMs, (unsigned)r.bytes);
        for (JsonObject item : doc["value"].as<JsonArray>()) {
            const char *name = item["name"] | "?";
            int64_t size = item["size"] | (int64_t)0;
            bool isFile = !item["file"].isNull();
            isFile ? files++ : folders++;
            if (files + folders <= 8) logLine("  %.60s  %lld B%s", name, (long long)size, isFile ? "" : "  (folder)");
            if (isFile && size > biggest.size) {
                snprintf(biggest.name, sizeof(biggest.name), "%s", name);
                biggest.size = size;
                free(biggest.url);
                biggest.url = psDup(item["@microsoft.graph.downloadUrl"] | "");
            }
        }
        logLine("  %d files, %d folders", files, folders);
    }
    b.clear();
    if (!files) {
        logLine("No files: copy the reference job into OneDrive\\Apps\\<app name>.");
        return;
    }
    if (!biggest.url || !biggest.url[0]) {
        logLine("The file has no download URL.");
        free(biggest.url);
        return;
    }
    logLine("Download %.50s (URL %u chars)", biggest.name, (unsigned)strlen(biggest.url));
    step = "download";
    File f = SD.open(OneDriveSpike::DOWNLOAD_PATH, FILE_WRITE);
    if (!f) {
        logLine("%s could not be opened.", OneDriveSpike::DOWNLOAD_PATH);
        free(biggest.url);
        return;
    }
    r = request(biggest.url, nullptr, nullptr, nullptr, &f);
    f.close();
    free(biggest.url);
    if (r.status != 200) {
        logLine("Download failed: HTTP %d after %u B", r.status, (unsigned)r.bytes);
        return;
    }
    unsigned rate = (unsigned)(r.bytes * 1000ULL / 1024 / (r.ms ? r.ms : 1));
    logLine("Downloaded %u of %lld B in %u.%u s, %u KB/s (connect %u ms)", (unsigned)r.bytes, (long long)biggest.size,
            (unsigned)(r.ms / 1000), (unsigned)(r.ms / 100 % 10), rate, (unsigned)r.connectMs);
}

void writeResults() {
    File f = SD.open(OneDriveSpike::RESULT_PATH, FILE_APPEND);
    if (!f) return;
    uint32_t up = millis() / 1000;
    f.printf("--- Spike S5, %u:%02u:%02u after boot\n", (unsigned)(up / 3600), (unsigned)(up / 60 % 60),
             (unsigned)(up % 60));
    for (int i = 0; i < lines_n; i++) f.printf("%s\n", lines[i]);
    f.close();
}

void runTest() {
    lowestFree = lowestBlock = SIZE_MAX;
    lowestDuring = "";
    step = "start";
    logMemory("Start");
    logLine("Machine %s; uptime %u s", MachineService::online() ? "connected" : "not connected", (unsigned)(millis() / 1000));
    if (!readClientId()) return;
    step = "DNS";
    const char *hosts[] = {"login.microsoftonline.com", "graph.microsoft.com"};
    for (const char *host : hosts) {
        IPAddress ip;
        uint32_t t = millis();
        int ok = WiFi.hostByName(host, ip);
        logLine("DNS %s: %s in %u ms", host, ok == 1 ? ip.toString().c_str() : "FAILED", (unsigned)(millis() - t));
    }
    if (!chunk) chunk = (char *)psAlloc(CHUNK);
    if (!chunk) {
        logLine("No memory for the read buffer.");
        return;
    }
    uint32_t t0 = millis();
    bool in = refreshSignIn();
    if (!in && !cancelRequested) in = deviceSignIn();
    if (in && !cancelRequested) listAndDownload();
    if (cancelRequested) logLine("Cancelled.");
    logLine("Lowest RAM %u KB free (during %s), smallest largest block %u KB", (unsigned)(lowestFree / 1024),
            lowestDuring, (unsigned)(lowestBlock / 1024));
    logMemory("End");
    logLine("Total %u s", (unsigned)((millis() - t0) / 1000));
    free(accessToken);
    accessToken = nullptr;
}

void task(void *) {
    runTest();
    writeResults();
    codeVisible = false;
    taskRunning = false;
    vTaskDelete(nullptr);
}

}  // namespace

const char *OneDriveSpike::reason() {
    if (taskRunning) return "The test is running.";
    if (WiFi.status() != WL_CONNECTED) return "The display isn't on WiFi.";
    if (!FileService::displayCardReady()) return "Insert the display SD, with the client ID on it.";
    return nullptr;
}

bool OneDriveSpike::start() {
    if (reason()) return false;
    lines_n = 0;
    codeVisible = false;
    cancelRequested = false;
    taskRunning = true;
    // Core 0, like the other worker tasks (02 §7); TLS needs a deep stack
    if (xTaskCreatePinnedToCore(task, "s5", 12288, nullptr, 1, nullptr, 0) != pdPASS) {
        taskRunning = false;
        logLine("The task could not start.");
        return false;
    }
    return true;
}

void OneDriveSpike::forget() {
    if (taskRunning) return;
    Preferences prefs;
    prefs.begin(PREFS, false);
    prefs.remove("refresh");
    prefs.end();
}

bool OneDriveSpike::signedIn() {
    Preferences prefs;
    prefs.begin(PREFS, true);
    bool kept = prefs.isKey("refresh");
    prefs.end();
    return kept;
}

#endif

void OneDriveSpike::cancel() { cancelRequested = true; }
bool OneDriveSpike::running() { return taskRunning; }
int OneDriveSpike::lineCount() { return lines_n; }
const char *OneDriveSpike::line(int i) { return i >= 0 && i < lines_n ? lines[i] : ""; }
bool OneDriveSpike::codeShown() { return codeVisible; }
const char *OneDriveSpike::userCode() { return codeText; }
const char *OneDriveSpike::verifyUri() { return uriText; }
