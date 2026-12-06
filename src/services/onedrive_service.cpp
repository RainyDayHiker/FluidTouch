#include "services/onedrive_service.h"

#include "services/job_service.h"
#include "services/onedrive_http.h"
#include "services/outline_service.h"
#include "services/preview_service.h"
#include "services/transform_service.h"
#include <Arduino.h>
#include <ArduinoJson.h>
#include <Preferences.h>
#include <SD.h>
#include <WiFi.h>
#include <algorithm>
#include <esp_heap_caps.h>
#include <mutex>
#include <string.h>
#include <string>

// The app's registration with Microsoft (06, S5 procedure): personal accounts, public client
// flows on, Files.ReadWrite.AppFolder and offline_access. A public client's ID is not a secret.
#ifdef FLUIDTOUCH_SIM
#define LRT_ONEDRIVE_CLIENT_ID "sim"  // the simulator's fake doesn't look at it
#endif
#ifndef LRT_ONEDRIVE_CLIENT_ID
#define LRT_ONEDRIVE_CLIENT_ID "4ff673b5-9b02-4976-98ee-cbf36ede56db"  // "LowRider Touch", personal accounts
#endif

const char *const OneDriveService::SOURCE = "OneDrive";

namespace {

const char *const CLIENT_ID = LRT_ONEDRIVE_CLIENT_ID;
const char *const SCOPE = "Files.ReadWrite.AppFolder offline_access";
const char *const DEVICECODE_URL = "https://login.microsoftonline.com/consumers/oauth2/v2.0/devicecode";
const char *const TOKEN_URL = "https://login.microsoftonline.com/consumers/oauth2/v2.0/token";
const char *const LIST_URL = "https://graph.microsoft.com/v1.0/me/drive/special/approot/children?$top=200";
const char *const ITEM_URL = "https://graph.microsoft.com/v1.0/me/drive/items/";
const char *const PREFS = "lrt-onedrive";
const char *const TEMP_PATH = "/lrt/onedrive.tmp";
const size_t TOKEN_MAX = 4096;
const uint32_t ACCESS_MARGIN_MS = 60000;  // refreshed when less than this is left

std::mutex lock;

// Sign-in
bool loaded = false;  // the kept refresh token read from NVS
volatile OneDriveService::Auth authState = OneDriveService::SIGNED_OUT;
char *refreshToken = nullptr;  // PSRAM; the task's copy while it runs
char *accessToken = nullptr;   // PSRAM; task only
uint32_t accessUntilMs = 0;
char userCodeText[16] = "";
char uriText[64] = "";
char signInErrorText[160] = "";
volatile bool cancelFlag = false;
// The task's word for the main loop: keep the new refresh token, or forget it
volatile bool keepRefresh = false;
volatile bool forgetRefresh = false;

// The list
OneDriveService::Entry *entries = nullptr;  // PSRAM
volatile int entryCount = 0;
volatile bool listTruncated = false;
volatile OneDriveService::ListState listStateValue = OneDriveService::LIST_IDLE;
volatile uint32_t generation = 0;
char listErrorText[160] = "";

// Download
OneDriveService::Entry dlEntry;
volatile bool dlRunning = false;  // from download() until the file is chosen or it failed
volatile uint32_t dlBytes = 0;
volatile bool dlWritten = false;  // the task has it in TEMP_PATH
int dlIndex = -1;
OneDriveService::Entry delEntry;
char noticeText[160] = "";

// The task
volatile bool taskRunning = false;
volatile int pendingOp = 0;

char *psDup(const char *s, size_t max = TOKEN_MAX) {
    size_t n = strnlen(s, max);
    char *d = (char *)heap_caps_malloc(n + 1, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!d) return nullptr;
    memcpy(d, s, n);
    d[n] = 0;
    return d;
}

void setText(char *out, size_t len, const char *text) {
    std::lock_guard<std::mutex> g(lock);
    snprintf(out, len, "%s", text);
}

// application/x-www-form-urlencoded, or a URL's path segment
void encode(std::string &out, const char *value) {
    static const char hex[] = "0123456789ABCDEF";
    for (const unsigned char *p = (const unsigned char *)value; *p; p++) {
        if (isalnum(*p) || *p == '-' || *p == '_' || *p == '.' || *p == '~') {
            out += (char)*p;
        } else {
            out += '%';
            out += hex[*p >> 4];
            out += hex[*p & 15];
        }
    }
}

struct Form {
    std::string text;
    Form &add(const char *k, const char *v) {
        if (!text.empty()) text += '&';
        text += k;
        text += '=';
        encode(text, v);
        return *this;
    }
};

bool isGcodeName(const char *name) {
    static const char *const extensions[] = {".gcode", ".gc", ".nc", ".ngc", ".tap"};
    const char *dot = strrchr(name, '.');
    if (!dot) return false;
    for (const char *ext : extensions) {
        if (strcasecmp(dot, ext) == 0) return true;
    }
    return false;
}

// "2026-11-01T19:40:54Z" or with fractions of a second -> seconds since 1970 (UTC), 0 if not
time_t parseIso(const char *s) {
    int y, mo, d, hh, mm, ss;
    if (sscanf(s, "%d-%d-%dT%d:%d:%d", &y, &mo, &d, &hh, &mm, &ss) != 6) return 0;
    return OneDriveHttp::utcSeconds(y, mo, d, hh, mm, ss);
}

// The error word and description of a sign-in reply
void authError(const OneDriveHttp::Body &b, char *error, size_t errorLen, char *description, size_t descLen) {
    error[0] = description[0] = 0;
    JsonDocument doc;
    if (!b.data || deserializeJson(doc, b.data, b.len)) return;
    snprintf(error, errorLen, "%s", (const char *)(doc["error"] | ""));
    snprintf(description, descLen, "%s", (const char *)(doc["error_description"] | ""));
}

// Graph's error message, if the reply has one
void graphError(const OneDriveHttp::Body &b, char *out, size_t len) {
    out[0] = 0;
    JsonDocument doc;
    if (!b.data || deserializeJson(doc, b.data, b.len)) return;
    snprintf(out, len, "%s", (const char *)(doc["error"]["message"] | (const char *)(doc["error"]["code"] | "")));
}

// A reply that carries tokens: kept (the refresh token by the main loop, in NVS)
bool takeTokens(const OneDriveHttp::Body &b) {
    JsonDocument doc;
    if (!b.data || deserializeJson(doc, b.data, b.len)) return false;
    const char *access = doc["access_token"] | "";
    const char *refresh = doc["refresh_token"] | "";
    if (!access[0]) return false;
    heap_caps_free(accessToken);
    accessToken = psDup(access);
    int seconds = doc["expires_in"] | 3600;
    accessUntilMs = millis() + (uint32_t)seconds * 1000 - ACCESS_MARGIN_MS;
    if (refresh[0]) {
        std::lock_guard<std::mutex> g(lock);
        heap_caps_free(refreshToken);
        refreshToken = psDup(refresh);
        keepRefresh = true;
    }
    return accessToken != nullptr;
}

void failList(const char *text) {
    setText(listErrorText, sizeof(listErrorText), text);
    listStateValue = OneDriveService::LIST_FAILED;
    generation = generation + 1;
}

void noAnswer(const OneDriveHttp::Reply &r, const char *what) {
    char text[160];
    if (r.status < 0) {
        snprintf(text, sizeof(text), "OneDrive didn't answer: %s.", r.error);
    } else {
        snprintf(text, sizeof(text), "OneDrive refused %s (HTTP %d).", what, r.status);
    }
    failList(text);
}

void signedOut(const char *why) {
    setText(signInErrorText, sizeof(signInErrorText), why);
    heap_caps_free(accessToken);
    accessToken = nullptr;
    accessUntilMs = 0;
    forgetRefresh = true;
    authState = OneDriveService::SIGNED_OUT;
    listStateValue = OneDriveService::LIST_IDLE;
    generation = generation + 1;
}

bool onDownloadBytes(size_t bytes, void *) {
    dlBytes = (uint32_t)bytes;
    return true;
}

}  // namespace

// --- The worker task --------------------------------------------------------------------------

bool OneDriveService::ensureAccess() {
    if (accessToken && (int32_t)(accessUntilMs - millis()) > 0) return true;
    char *refresh;
    {
        std::lock_guard<std::mutex> g(lock);
        refresh = refreshToken ? psDup(refreshToken) : nullptr;
    }
    if (!refresh) {
        signedOut("");
        return false;
    }
    Form form;
    form.add("grant_type", "refresh_token").add("client_id", CLIENT_ID).add("refresh_token", refresh).add("scope", SCOPE);
    heap_caps_free(refresh);
    OneDriveHttp::Body b;
    OneDriveHttp::Reply r = OneDriveHttp::request("POST", TOKEN_URL, form.text.c_str(), nullptr, &b, nullptr);
    if (r.status == 200 && takeTokens(b)) return true;
    if (r.status == 400 || r.status == 401) {
        char error[48], description[120];
        authError(b, error, sizeof(error), description, sizeof(description));
        Serial.printf("OneDrive: refresh refused: %s %s\n", error, description);
        signedOut("The sign-in has expired. Sign in again.");
        return false;
    }
    noAnswer(r, "the sign-in");
    return false;
}

bool OneDriveService::doSignIn() {
    Form form;
    form.add("client_id", CLIENT_ID).add("scope", SCOPE);
    OneDriveHttp::Body b;
    OneDriveHttp::Reply r = OneDriveHttp::request("POST", DEVICECODE_URL, form.text.c_str(), nullptr, &b, nullptr);
    char error[48], description[120];
    if (r.status != 200) {
        char text[160];
        if (r.status < 0) {
            snprintf(text, sizeof(text), "Microsoft didn't answer: %s.", r.error);
        } else {
            authError(b, error, sizeof(error), description, sizeof(description));
            snprintf(text, sizeof(text), "Microsoft refused the sign-in: %s.", error[0] ? error : "no reason given");
        }
        signedOut(text);
        return false;
    }
    std::string deviceCode;
    int interval = 5;
    uint32_t expiresMs = 900000;
    {
        JsonDocument doc;
        deserializeJson(doc, b.data, b.len);
        std::lock_guard<std::mutex> g(lock);
        snprintf(userCodeText, sizeof(userCodeText), "%s", (const char *)(doc["user_code"] | ""));
        snprintf(uriText, sizeof(uriText), "%s", (const char *)(doc["verification_uri"] | ""));
        deviceCode = (const char *)(doc["device_code"] | "");
        interval = doc["interval"] | 5;
        expiresMs = (uint32_t)(doc["expires_in"] | 900) * 1000;
    }
    b.clear();
    if (deviceCode.empty() || !userCodeText[0]) {
        signedOut("Microsoft's reply had no code.");
        return false;
    }
    generation = generation + 1;  // the code is there to show

    Form poll;
    poll.add("grant_type", "urn:ietf:params:oauth:grant-type:device_code").add("client_id", CLIENT_ID).add("device_code", deviceCode.c_str());
    uint32_t started = millis();
    while (millis() - started < expiresMs) {
        for (int i = 0; i < interval * 10 && !cancelFlag; i++) delay(100);
        if (cancelFlag) {
            signedOut("");
            return false;
        }
        r = OneDriveHttp::request("POST", TOKEN_URL, poll.text.c_str(), nullptr, &b, nullptr);
        if (r.status == 200 && takeTokens(b)) {
            setText(signInErrorText, sizeof(signInErrorText), "");
            authState = OneDriveService::SIGNED_IN;
            generation = generation + 1;
            return true;
        }
        if (r.status < 0) {
            b.clear();
            continue;  // a poll that didn't get through: the next one may
        }
        authError(b, error, sizeof(error), description, sizeof(description));
        b.clear();
        if (strcmp(error, "authorization_pending") == 0) continue;
        if (strcmp(error, "slow_down") == 0) {
            interval += 5;
            continue;
        }
        char text[160];
        snprintf(text, sizeof(text), "%s",
                 strcmp(error, "authorization_declined") == 0 ? "The sign-in was declined on the phone."
                 : strcmp(error, "expired_token") == 0        ? "The code expired before it was entered."
                                                              : "Microsoft refused the sign-in.");
        signedOut(text);
        return false;
    }
    signedOut("The code expired before it was entered.");
    return false;
}

void OneDriveService::doList() {
    listStateValue = LIST_LOADING;
    if (!ensureAccess()) return;
    if (!entries) {
        entries = (Entry *)heap_caps_malloc(sizeof(Entry) * MAX_ENTRIES, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (!entries) {
            failList("Not enough memory for the list.");
            return;
        }
    }
    OneDriveHttp::Body b;
    OneDriveHttp::Reply r;
    for (int attempt = 0; attempt < 2; attempt++) {
        b.clear();
        r = OneDriveHttp::request("GET", LIST_URL, nullptr, accessToken, &b, nullptr);
        if (r.status != 401 || attempt) break;
        accessUntilMs = millis();  // refused: a new access token, once
        if (!ensureAccess()) return;
    }
    if (r.status != 200) {
        noAnswer(r, "the list");
        return;
    }
    JsonDocument filter;
    filter["value"][0]["id"] = true;
    filter["value"][0]["name"] = true;
    filter["value"][0]["size"] = true;
    filter["value"][0]["lastModifiedDateTime"] = true;
    filter["value"][0]["file"] = true;
    filter["@odata.nextLink"] = true;
    JsonDocument doc;
    if (deserializeJson(doc, b.data, b.len, DeserializationOption::Filter(filter))) {
        failList("OneDrive's list could not be read.");
        return;
    }
    int n = 0;
    bool more = !doc["@odata.nextLink"].isNull();
    for (JsonObject item : doc["value"].as<JsonArray>()) {
        const char *name = item["name"] | "";
        if (item["file"].isNull() || !isGcodeName(name)) continue;  // flat, G-code only (§7)
        if (n >= MAX_ENTRIES) {
            more = true;
            break;
        }
        Entry &e = entries[n++];
        snprintf(e.name, sizeof(e.name), "%s", name);
        snprintf(e.id, sizeof(e.id), "%s", (const char *)(item["id"] | ""));
        e.size = (int32_t)(item["size"] | (int64_t)0);
        time_t saved = parseIso(item["lastModifiedDateTime"] | "");
        e.age = saved && r.date ? (int32_t)std::max<int64_t>(0, (int64_t)r.date - (int64_t)saved) : -1;
    }
    // Newest first (D119); unknown ages last
    std::sort(entries, entries + n, [](const Entry &a, const Entry &b) {
        if ((a.age < 0) != (b.age < 0)) return b.age < 0;
        if (a.age != b.age) return a.age < b.age;
        return strcasecmp(a.name, b.name) < 0;
    });
    entryCount = n;
    listTruncated = more;
    listStateValue = LIST_READY;
    generation = generation + 1;
}

void OneDriveService::doDownload() {
    auto fail = [](const char *text) {
        setText(noticeText, sizeof(noticeText), text);
        dlRunning = false;
    };
    if (!ensureAccess()) {
        fail(authState == SIGNED_OUT ? "The sign-in has expired. Sign in again." : listErrorText);
        return;
    }
    // The item, for its download address (good for a short while, and needs no token)
    std::string url = ITEM_URL;
    encode(url, dlEntry.id);
    OneDriveHttp::Body b;
    OneDriveHttp::Reply r = OneDriveHttp::request("GET", url.c_str(), nullptr, accessToken, &b, nullptr);
    char text[160];
    if (r.status != 200) {
        if (r.status < 0) {
            snprintf(text, sizeof(text), "OneDrive didn't answer: %s.", r.error);
        } else if (r.status == 404) {
            snprintf(text, sizeof(text), "%s is no longer in OneDrive.", dlEntry.name);
        } else {
            snprintf(text, sizeof(text), "OneDrive refused the download (HTTP %d).", r.status);
        }
        fail(text);
        return;
    }
    std::string address;
    {
        JsonDocument doc;
        deserializeJson(doc, b.data, b.len);
        address = (const char *)(doc["@microsoft.graph.downloadUrl"] | "");
        dlEntry.size = (int32_t)(doc["size"] | (int64_t)dlEntry.size);
    }
    b.clear();
    if (address.empty()) {
        fail("OneDrive gave no address to download the file from.");
        return;
    }
    if (!SD.exists("/lrt")) SD.mkdir("/lrt");
    SD.remove(TEMP_PATH);
    File f = SD.open(TEMP_PATH, FILE_WRITE);
    if (!f) {
        fail("The display SD could not be written.");
        return;
    }
    dlBytes = 0;
    r = OneDriveHttp::request("GET", address.c_str(), nullptr, nullptr, nullptr, &f, onDownloadBytes, nullptr);
    f.close();
    if (r.status != 200 || (dlEntry.size >= 0 && r.bytes != (size_t)dlEntry.size)) {
        SD.remove(TEMP_PATH);
        if (r.status < 0) {
            snprintf(text, sizeof(text), "The download of %s failed: %s.", dlEntry.name, r.error);
        } else if (r.status != 200) {
            snprintf(text, sizeof(text), "The download of %s failed (HTTP %d).", dlEntry.name, r.status);
        } else {
            snprintf(text, sizeof(text), "The download of %s stopped at %u of %ld bytes.", dlEntry.name,
                     (unsigned)r.bytes, (long)dlEntry.size);
        }
        fail(text);
        return;
    }
    dlWritten = true;  // the main loop moves it into the working folder and chooses it
}

void OneDriveService::doDelete() {
    if (!ensureAccess()) {
        if (authState != SIGNED_OUT) setText(noticeText, sizeof(noticeText), listErrorText);
        return;
    }
    std::string url = ITEM_URL;
    encode(url, delEntry.id);
    OneDriveHttp::Body b;
    OneDriveHttp::Reply r = OneDriveHttp::request("DELETE", url.c_str(), nullptr, accessToken, &b, nullptr);
    if (r.status != 204 && r.status != 404) {
        char text[160], why[96];
        graphError(b, why, sizeof(why));
        if (r.status < 0) {
            snprintf(text, sizeof(text), "%s was not deleted: OneDrive didn't answer (%s).", delEntry.name, r.error);
        } else {
            snprintf(text, sizeof(text), "%s was not deleted: %s (HTTP %d).", delEntry.name,
                     why[0] ? why : "OneDrive refused", r.status);
        }
        setText(noticeText, sizeof(noticeText), text);
    }
    b.clear();
    doList();
}

void OneDriveService::run() {
    switch ((Op)pendingOp) {
    case OP_SIGN_IN:
        if (doSignIn()) doList();
        break;
    case OP_LIST:
        doList();
        break;
    case OP_DOWNLOAD:
        doDownload();
        break;
    case OP_DELETE:
        doDelete();
        break;
    default:
        break;
    }
}

void OneDriveService::task(void *) {
    run();
    pendingOp = OP_NONE;
    taskRunning = false;
    vTaskDelete(nullptr);
}

bool OneDriveService::begin(Op op) {
    if (taskRunning) return false;  // the callers have checked reason()
    pendingOp = op;
    taskRunning = true;
    // Core 0, like the other worker tasks (02 §7); TLS needs a deep stack (S5). Started for
    // each request, so its stack is internal RAM only while it runs
    if (xTaskCreatePinnedToCore(task, "onedrive", 12288, nullptr, 1, nullptr, 0) != pdPASS) {
        taskRunning = false;
        pendingOp = OP_NONE;
        return false;
    }
    return true;
}

// --- The screens' side ------------------------------------------------------------------------

namespace {

void load() {
    if (loaded) return;
    loaded = true;
    Preferences prefs;
    if (prefs.begin(PREFS, true)) {
        String kept = prefs.getString("refresh", "");
        prefs.end();
        if (kept.length()) {
            refreshToken = psDup(kept.c_str());
            authState = OneDriveService::SIGNED_IN;
        }
    }
}

}  // namespace

const char *OneDriveService::reason() {
    if (!CLIENT_ID[0]) return "This build has no OneDrive app registration (LRT_ONEDRIVE_CLIENT_ID).";
    if (WiFi.status() != WL_CONNECTED) return "The display isn't on WiFi.";
    if (taskRunning || dlRunning) return "Wait for OneDrive to answer.";
    return nullptr;
}

bool OneDriveService::busy() { return taskRunning || dlRunning; }

OneDriveService::Auth OneDriveService::auth() {
    load();
    return authState;
}

bool OneDriveService::signIn() {
    load();
    if (authState == SIGNING_IN || reason()) return false;
    {
        std::lock_guard<std::mutex> g(lock);
        userCodeText[0] = uriText[0] = signInErrorText[0] = 0;
    }
    cancelFlag = false;
    authState = SIGNING_IN;
    generation = generation + 1;
    if (!begin(OP_SIGN_IN)) {
        authState = SIGNED_OUT;
        return false;
    }
    return true;
}

void OneDriveService::cancelSignIn() { cancelFlag = true; }

const char *OneDriveService::userCode() { return userCodeText; }
const char *OneDriveService::verifyUri() { return uriText; }
const char *OneDriveService::signInError() { return signInErrorText; }

void OneDriveService::signOut() {
    load();
    if (taskRunning) return;
    {
        std::lock_guard<std::mutex> g(lock);
        heap_caps_free(refreshToken);
        refreshToken = nullptr;
        signInErrorText[0] = 0;
    }
    heap_caps_free(accessToken);
    accessToken = nullptr;
    accessUntilMs = 0;
    Preferences prefs;
    if (prefs.begin(PREFS, false)) {
        prefs.remove("refresh");
        prefs.end();
    }
    authState = SIGNED_OUT;
    listStateValue = LIST_IDLE;
    entryCount = 0;
    generation = generation + 1;
}

bool OneDriveService::list() {
    load();
    if (authState != SIGNED_IN) return false;
    const char *why = reason();
    if (why) {
        if (taskRunning) return false;  // a listing comes at the end of what runs anyway
        failList(why);
        return false;
    }
    listStateValue = LIST_LOADING;
    if (!begin(OP_LIST)) {
        failList("The display could not start the request.");
        return false;
    }
    return true;
}

OneDriveService::ListState OneDriveService::listState() { return listStateValue; }
const char *OneDriveService::listError() { return listErrorText; }
int OneDriveService::count() { return listStateValue == LIST_READY ? entryCount : 0; }
const OneDriveService::Entry &OneDriveService::entry(int i) { return entries[i]; }
bool OneDriveService::truncated() { return listTruncated; }
uint32_t OneDriveService::listGeneration() { return generation; }

bool OneDriveService::download(int i) {
    if (i < 0 || i >= count() || reason()) return false;
    if (!FileService::displayCardReady()) {
        setText(noticeText, sizeof(noticeText), "Insert the display SD: a file from OneDrive is downloaded to it.");
        return false;
    }
    dlEntry = entries[i];
    dlIndex = i;
    dlBytes = 0;
    dlWritten = false;
    dlRunning = true;
    if (!begin(OP_DOWNLOAD)) {
        dlRunning = false;
        return false;
    }
    return true;
}

bool OneDriveService::downloading() { return dlRunning; }
const char *OneDriveService::downloadName() { return dlEntry.name; }
float OneDriveService::downloadProgress() {
    return dlEntry.size > 0 ? std::min(1.0f, (float)dlBytes / (float)dlEntry.size) : 0.0f;
}

const char *OneDriveService::takeNotice() {
    static char shown[sizeof(noticeText)];
    std::lock_guard<std::mutex> g(lock);
    if (!noticeText[0]) return nullptr;
    snprintf(shown, sizeof(shown), "%s", noticeText);
    noticeText[0] = 0;
    return shown;
}

bool OneDriveService::remove(int i) {
    if (i < 0 || i >= count() || reason()) return false;
    delEntry = entries[i];
    listStateValue = LIST_LOADING;
    if (begin(OP_DELETE)) return true;
    listStateValue = LIST_READY;
    return false;
}

void OneDriveService::poll() {
    // NVS from the main loop only
    if (keepRefresh) {
        keepRefresh = false;
        std::string kept;
        {
            std::lock_guard<std::mutex> g(lock);
            if (refreshToken) kept = refreshToken;
        }
        Preferences prefs;
        if (!kept.empty() && prefs.begin(PREFS, false)) {
            prefs.putString("refresh", kept.c_str());
            prefs.end();
        }
    }
    if (forgetRefresh) {
        forgetRefresh = false;
        {
            std::lock_guard<std::mutex> g(lock);
            heap_caps_free(refreshToken);
            refreshToken = nullptr;
        }
        Preferences prefs;
        if (prefs.begin(PREFS, false)) {
            prefs.remove("refresh");
            prefs.end();
        }
    }

    // A downloaded file into the working folder, once nothing else uses it, and chosen (§7, as a
    // new job is, 10 §5)
    if (!dlWritten || taskRunning) return;
    OutlineService::State os = OutlineService::state();
    JobService::Prep prep = JobService::prep();
    if (PreviewService::busy() || TransformService::state() != TransformService::IDLE ||
        os == OutlineService::WRITING || os == OutlineService::UPLOADING || prep == JobService::PREP_UPLOADING ||
        prep == JobService::PREP_CONFIRM_REPLACE) {
        return;
    }
    dlWritten = false;
    dlRunning = false;
    TransformService::clear();
    OutlineService::clear();
    PreviewService::clear();
    char path[FileService::PATH_LEN];
    FileService::join(path, sizeof(path), PreviewService::WORK_FOLDER, dlEntry.name);
    if (!PreviewService::clearWork() || !SD.rename(TEMP_PATH, path)) {
        SD.remove(TEMP_PATH);
        setText(noticeText, sizeof(noticeText), "The display SD's working folder could not be written.");
        return;
    }
    JobService::chooseNew(path, dlEntry.name, dlEntry.size, SOURCE);
}
