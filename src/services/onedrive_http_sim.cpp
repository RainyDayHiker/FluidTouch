// The simulator's OneDrive (it has no HTTPS): answers the inbox's requests as Microsoft's
// sign-in and Graph do (the replies' shapes as S5 saw them), from SIM_FOLDER on the simulated
// display SD. Files there are the app folder; these files in it change how it answers:
//
//   _offline   every request fails, as with no internet
//   _expired   the refresh token is refused (invalid_grant): "sign in again"
//   _slow      downloads at 40 KB/s instead of 400 KB/s
//
// The sign-in code is "accepted" on the third poll. Each request takes 300 ms, as a stand-in
// for the TLS handshake (1.4 to 2.2 s on the device, S5).
#ifdef FLUIDTOUCH_SIM

#include "services/onedrive_http.h"

#include <Arduino.h>
#include <SD.h>
#include <string>
#include <string.h>
#include <time.h>

namespace {

const char *const AUTH = "https://login.microsoftonline.com/consumers/oauth2/v2.0/";
const char *const GRAPH = "https://graph.microsoft.com/v1.0/me/drive/";
const char *const DOWNLOAD = "https://sim.microsoftpersonalcontent.invalid/download/";

int polls = 0;
int tokenCount = 0;

bool marker(const char *name) {
    std::string p = std::string(OneDriveHttp::SIM_FOLDER) + "/" + name;
    return SD.exists(p.c_str());
}

bool starts(const char *s, const char *prefix) { return strncmp(s, prefix, strlen(prefix)) == 0; }

// An item id from a file name: letters, digits, '.', '-', '_' as they are, others as !XX
std::string idOf(const char *name) {
    std::string id;
    for (const unsigned char *p = (const unsigned char *)name; *p; p++) {
        if (isalnum(*p) || *p == '.' || *p == '-' || *p == '_') {
            id += (char)*p;
        } else {
            char hex[4];
            snprintf(hex, sizeof(hex), "!%02X", *p);
            id += hex;
        }
    }
    return id;
}

// %XX first (the URL), then !XX (the id)
std::string nameOf(const char *id, size_t len) {
    std::string url;
    for (size_t i = 0; i < len; i++) {
        if (id[i] == '%' && i + 2 < len) {
            url += (char)strtol(std::string(id + i + 1, 2).c_str(), nullptr, 16);
            i += 2;
        } else {
            url += id[i];
        }
    }
    std::string name;
    for (size_t i = 0; i < url.size(); i++) {
        if (url[i] == '!' && i + 2 < url.size()) {
            name += (char)strtol(url.substr(i + 1, 2).c_str(), nullptr, 16);
            i += 2;
        } else {
            name += url[i];
        }
    }
    return name;
}

std::string jsonText(const char *s) {
    std::string out;
    for (const char *p = s; *p; p++) {
        if (*p == '"' || *p == '\\') out += '\\';
        out += *p;
    }
    return out;
}

void isoTime(char *out, size_t len, time_t t) {
    struct tm tm;
    gmtime_s(&tm, &t);
    strftime(out, len, "%Y-%m-%dT%H:%M:%SZ", &tm);
}

OneDriveHttp::Reply reply(int status, const std::string &json, OneDriveHttp::Body *body) {
    OneDriveHttp::Reply r;
    r.status = status;
    r.date = time(nullptr);
    r.bytes = json.size();
    if (body && !body->append(json.c_str(), json.size())) {
        r.status = -1;
        snprintf(r.error, sizeof(r.error), "the reply is too long");
    }
    return r;
}

std::string tokens() {
    char json[512];
    tokenCount++;
    snprintf(json, sizeof(json),
             "{\"token_type\":\"Bearer\",\"scope\":\"Files.ReadWrite.AppFolder\",\"expires_in\":3599,"
             "\"ext_expires_in\":3599,\"access_token\":\"sim-access-%d\",\"refresh_token\":\"sim-refresh-%d\"}",
             tokenCount, tokenCount);
    return json;
}

OneDriveHttp::Reply token(const char *form, OneDriveHttp::Body *body) {
    if (strstr(form, "grant_type=refresh_token")) {
        if (marker("_expired")) {
            return reply(400,
                         "{\"error\":\"invalid_grant\",\"error_description\":\"AADSTS70000: The refresh token has "
                         "expired due to inactivity. (simulated)\"}",
                         body);
        }
        return reply(200, tokens(), body);
    }
    if (++polls < 3) {
        return reply(400,
                     "{\"error\":\"authorization_pending\",\"error_description\":\"AADSTS70016: OAuth 2.0 device flow "
                     "error. Authorization is pending.\"}",
                     body);
    }
    return reply(200, tokens(), body);
}

OneDriveHttp::Reply list(OneDriveHttp::Body *body) {
    std::string json = "{\"@odata.context\":\"https://graph.microsoft.com/v1.0/$metadata#Collection(driveItem)\","
                       "\"value\":[";
    File dir = SD.open(OneDriveHttp::SIM_FOLDER);
    bool first = true;
    if (dir && dir.isDirectory()) {
        for (File f = dir.openNextFile(); f; f = dir.openNextFile()) {
            const char *slash = strrchr(f.name(), '/');
            const char *name = slash ? slash + 1 : f.name();
            if (name[0] == '_') continue;
            char when[32];
            isoTime(when, sizeof(when), f.getLastWrite());
            char item[600];
            if (f.isDirectory()) {
                snprintf(item, sizeof(item),
                         "{\"id\":\"%s\",\"name\":\"%s\",\"size\":0,\"lastModifiedDateTime\":\"%s\","
                         "\"folder\":{\"childCount\":0}}",
                         idOf(name).c_str(), jsonText(name).c_str(), when);
            } else {
                snprintf(item, sizeof(item),
                         "{\"id\":\"%s\",\"name\":\"%s\",\"size\":%lu,\"lastModifiedDateTime\":\"%s\","
                         "\"file\":{\"mimeType\":\"application/octet-stream\"}}",
                         idOf(name).c_str(), jsonText(name).c_str(), (unsigned long)f.size(), when);
            }
            json += first ? "" : ",";
            json += item;
            first = false;
        }
    }
    json += "]}";
    return reply(200, json, body);
}

OneDriveHttp::Reply item(const std::string &name, OneDriveHttp::Body *body) {
    std::string path = std::string(OneDriveHttp::SIM_FOLDER) + "/" + name;
    File f = SD.open(path.c_str());
    if (!f || f.isDirectory()) {
        return reply(404, "{\"error\":{\"code\":\"itemNotFound\",\"message\":\"The resource could not be found.\"}}", body);
    }
    char json[900];
    snprintf(json, sizeof(json),
             "{\"id\":\"%s\",\"name\":\"%s\",\"size\":%lu,\"@microsoft.graph.downloadUrl\":\"%s%s\","
             "\"file\":{\"mimeType\":\"application/octet-stream\"}}",
             idOf(name.c_str()).c_str(), jsonText(name.c_str()).c_str(), (unsigned long)f.size(), DOWNLOAD,
             idOf(name.c_str()).c_str());
    return reply(200, json, body);
}

OneDriveHttp::Reply download(const std::string &name, File *sink, OneDriveHttp::Progress progress, void *ctx) {
    OneDriveHttp::Reply r;
    r.date = time(nullptr);
    std::string path = std::string(OneDriveHttp::SIM_FOLDER) + "/" + name;
    File f = SD.open(path.c_str());
    if (!f) {
        r.status = 404;
        return r;
    }
    r.status = 200;
    const size_t chunk = 4096;
    uint32_t msPerChunk = marker("_slow") ? 100 : 10;
    uint8_t buf[chunk];
    for (;;) {
        int n = f.read(buf, chunk);
        if (n <= 0) break;
        if (sink && sink->write(buf, n) != (size_t)n) {
            r.status = -1;
            snprintf(r.error, sizeof(r.error), "the display SD could not be written");
            break;
        }
        r.bytes += n;
        delay(msPerChunk);
        if (progress && !progress(r.bytes, ctx)) {
            r.status = -1;
            snprintf(r.error, sizeof(r.error), "cancelled");
            break;
        }
    }
    return r;
}

}  // namespace

OneDriveHttp::Reply OneDriveHttp::request(const char *method, const char *url, const char *form, const char *bearer,
                                          Body *body, File *sink, Progress progress, void *ctx) {
    delay(300);
    if (marker("_offline")) {
        Reply r;
        snprintf(r.error, sizeof(r.error), "ESP_ERR_HTTP_CONNECT (simulated: no internet)");
        return r;
    }
    if (starts(url, AUTH)) {
        const char *what = url + strlen(AUTH);
        if (strcmp(what, "devicecode") == 0) {
            polls = 0;
            return reply(200,
                         "{\"user_code\":\"SIMC0DE7\",\"device_code\":\"sim-device-code\",\"verification_uri\":"
                         "\"https://www.microsoft.com/link\",\"expires_in\":900,\"interval\":1,\"message\":\"To sign "
                         "in, use a web browser to open the page https://www.microsoft.com/link and enter the code "
                         "SIMC0DE7 to authenticate.\"}",
                         body);
        }
        if (strcmp(what, "token") == 0) return token(form ? form : "", body);
        return reply(404, "{}", body);
    }
    if (starts(url, DOWNLOAD)) {
        const char *id = url + strlen(DOWNLOAD);
        return download(nameOf(id, strlen(id)), sink, progress, ctx);
    }
    if (starts(url, GRAPH)) {
        if (!bearer || !starts(bearer, "sim-access-")) {
            return reply(401, "{\"error\":{\"code\":\"InvalidAuthenticationToken\",\"message\":\"Access token is empty.\"}}",
                         body);
        }
        const char *what = url + strlen(GRAPH);
        if (starts(what, "special/approot/children")) return list(body);
        if (starts(what, "items/")) {
            const char *id = what + strlen("items/");
            const char *end = strchr(id, '?');
            std::string name = nameOf(id, end ? (size_t)(end - id) : strlen(id));
            if (strcmp(method, "DELETE") == 0) {
                std::string path = std::string(SIM_FOLDER) + "/" + name;
                if (!SD.remove(path.c_str())) return reply(404, "{\"error\":{\"code\":\"itemNotFound\"}}", body);
                return reply(204, "", body);
            }
            return item(name, body);
        }
    }
    return reply(404, "{\"error\":{\"code\":\"BadRequest\"}}", body);
}

#endif
