#include "services/onedrive_http.h"

#include <Arduino.h>
#include <esp_heap_caps.h>
#include <string.h>

bool OneDriveHttp::Body::append(const char *p, size_t n) {
    if (len + n + 1 > cap) {
        size_t want = cap ? cap * 2 : 8192;
        while (want < len + n + 1) want *= 2;
        if (want > MAX + 1) want = MAX + 1;
        if (len + n + 1 > want) return false;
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

// Howard Hinnant's days-from-civil
time_t OneDriveHttp::utcSeconds(int y, int m, int d, int hh, int mm, int ss) {
    y -= m <= 2;
    const int era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = (unsigned)(y - era * 400);
    const unsigned doy = (153 * (unsigned)(m + (m > 2 ? -3 : 9)) + 2) / 5 + (unsigned)d - 1;
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    int64_t days = (int64_t)era * 146097 + (int64_t)doe - 719468;
    return (time_t)(days * 86400 + hh * 3600 + mm * 60 + ss);
}

void OneDriveHttp::Body::clear() {
    heap_caps_free(data);
    data = nullptr;
    len = cap = 0;
}

#ifndef FLUIDTOUCH_SIM

#include <esp_crt_bundle.h>
#include <esp_http_client.h>

namespace {

const size_t CHUNK = 4096;
const int TIMEOUT_MS = 20000;

const char *const MONTHS = "JanFebMarAprMayJunJulAugSepOctNovDec";

// "Thu, 04 Dec 2026 14:02:11 GMT" -> seconds since 1970 (UTC), 0 if it isn't that
time_t parseHttpDate(const char *s) {
    int d, y, hh, mm, ss;
    char mon[4] = "";
    if (sscanf(s, "%*3s, %d %3s %d %d:%d:%d", &d, mon, &y, &hh, &mm, &ss) != 6) return 0;
    const char *at = strstr(MONTHS, mon);
    if (!at || mon[0] == 0) return 0;
    unsigned m = (unsigned)((at - MONTHS) / 3 + 1);
    return OneDriveHttp::utcSeconds(y, (int)m, d, hh, mm, ss);
}

esp_err_t onEvent(esp_http_client_event_t *e) {
    if (e->event_id == HTTP_EVENT_ON_HEADER && e->header_key && e->header_value &&
        strcasecmp(e->header_key, "Date") == 0) {
        *(time_t *)e->user_data = parseHttpDate(e->header_value);
    }
    return ESP_OK;
}

}  // namespace

OneDriveHttp::Reply OneDriveHttp::request(const char *method, const char *url, const char *form, const char *bearer,
                                          Body *body, File *sink, Progress progress, void *ctx) {
    Reply r;
    esp_http_client_config_t cfg = {};
    cfg.url = url;
    cfg.method = strcmp(method, "POST") == 0     ? HTTP_METHOD_POST
                 : strcmp(method, "DELETE") == 0 ? HTTP_METHOD_DELETE
                                                 : HTTP_METHOD_GET;
    cfg.crt_bundle_attach = esp_crt_bundle_attach;
    cfg.timeout_ms = TIMEOUT_MS;
    cfg.buffer_size = CHUNK;
    cfg.buffer_size_tx = CHUNK;  // the Authorization header is about 1.5 KB (S5)
    cfg.disable_auto_redirect = true;
    cfg.event_handler = onEvent;
    cfg.user_data = &r.date;
    esp_http_client_handle_t c = esp_http_client_init(&cfg);
    if (!c) {
        snprintf(r.error, sizeof(r.error), "the HTTP client could not start");
        return r;
    }
    char *chunk = (char *)heap_caps_malloc(CHUNK, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    char *auth = nullptr;
    if (form) esp_http_client_set_header(c, "Content-Type", "application/x-www-form-urlencoded");
    if (bearer) {
        auth = (char *)heap_caps_malloc(strlen(bearer) + 8, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (auth) {
            strcpy(auth, "Bearer ");
            strcat(auth, bearer);
            esp_http_client_set_header(c, "Authorization", auth);
        }
    }
    int formLen = form ? (int)strlen(form) : 0;
    esp_err_t err = chunk ? esp_http_client_open(c, formLen) : ESP_ERR_NO_MEM;
    if (err != ESP_OK) {
        int tlsCode = 0, tlsFlags = 0;
        esp_http_client_get_and_clear_last_tls_error(c, &tlsCode, &tlsFlags);
        if (tlsCode) {
            snprintf(r.error, sizeof(r.error), "%s (TLS -0x%04X)", esp_err_to_name(err), (unsigned)tlsCode);
        } else {
            snprintf(r.error, sizeof(r.error), "%s", esp_err_to_name(err));
        }
    } else if (formLen && esp_http_client_write(c, form, formLen) != formLen) {
        snprintf(r.error, sizeof(r.error), "the request could not be sent");
    } else {
        esp_http_client_fetch_headers(c);
        r.status = esp_http_client_get_status_code(c);
        for (;;) {
            int n = esp_http_client_read(c, chunk, CHUNK);
            if (n < 0) {
                snprintf(r.error, sizeof(r.error), "the reply broke off after %u bytes", (unsigned)r.bytes);
                r.status = -1;
                break;
            }
            if (n == 0) break;
            r.bytes += n;
            if (sink) {
                if (sink->write((const uint8_t *)chunk, n) != (size_t)n) {
                    snprintf(r.error, sizeof(r.error), "the display SD could not be written");
                    r.status = -1;
                    break;
                }
            } else if (body && !body->append(chunk, n)) {
                snprintf(r.error, sizeof(r.error), "the reply is too long");
                r.status = -1;
                break;
            }
            if (progress && !progress(r.bytes, ctx)) {
                snprintf(r.error, sizeof(r.error), "cancelled");
                r.status = -1;
                break;
            }
        }
        if (r.status > 0 && !esp_http_client_is_complete_data_received(c)) {
            snprintf(r.error, sizeof(r.error), "the reply ended early after %u bytes", (unsigned)r.bytes);
            r.status = -1;
        }
    }
    esp_http_client_close(c);
    esp_http_client_cleanup(c);
    heap_caps_free(auth);
    heap_caps_free(chunk);
    return r;
}

#endif
