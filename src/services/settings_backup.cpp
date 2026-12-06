#include "services/settings_backup.h"
#include "app/version.h"
#include "services/file_service.h"
#include "services/macro_service.h"
#include "services/settings_service.h"
#include <ArduinoJson.h>
#include <SD.h>
#include <stdio.h>
#include <string.h>

const char *const SettingsBackup::PATH = "/lrt/settings.json";

namespace {

const char *const TEMP_PATH = "/lrt/settings.tmp";
const int FORMAT = 1;
const char *const KIND_NAMES[] = {"empty", "file", "command"};

// The file's values, checked
struct Data {
    char madeBy[40];
    bool hasMachine;
    int slot;  // 0-based; 1-based in the file, as "Machine 1" on Settings
    char name[32];
    char ssid[33];
    char url[128];
    uint16_t port;
    SettingsService::Jog jog;
    SettingsService::Probe probe;
    SettingsService::LaserOffset laser;
    SettingsService::Display display;
    bool positionLog;
    MacroService::Macro macros[MacroService::SLOTS];
    int macroCount;
};

// Each check fills in why it failed; the first failure is the one reported
struct Check {
    char *error;
    size_t len;
    bool ok = true;
    Check(char *e, size_t l) : error(e), len(l) {}
    bool fail(const char *what, const char *why) {
        if (ok) snprintf(error, len, "The backup's %s %s.", what, why);
        ok = false;
        return false;
    }
    bool number(JsonVariantConst v, const char *what, float lo, float hi, float &out) {
        if (!v.is<float>()) return fail(what, "is missing");
        float f = v.as<float>();
        if (!(f >= lo && f <= hi)) return fail(what, "is out of range");
        out = f;
        return true;
    }
    bool integer(JsonVariantConst v, const char *what, long lo, long hi, long &out) {
        if (!v.is<long>()) return fail(what, "is missing");
        long n = v.as<long>();
        if (n < lo || n > hi) return fail(what, "is out of range");
        out = n;
        return true;
    }
    bool text(JsonVariantConst v, const char *what, char *out, size_t cap) {
        if (!v.is<const char *>()) return fail(what, "is missing");
        const char *s = v.as<const char *>();
        if (strlen(s) >= cap) return fail(what, "is too long");
        strcpy(out, s);
        return true;
    }
    bool steps(JsonVariantConst v, const char *what, float *out, int &count) {
        if (!v.is<JsonArrayConst>()) return fail(what, "is missing");
        JsonArrayConst a = v.as<JsonArrayConst>();
        if (a.size() < 1 || a.size() > (size_t)SettingsService::MAX_STEPS) return fail(what, "has the wrong count");
        count = 0;
        for (JsonVariantConst s : a) {
            if (!number(s, what, 0.001f, 10000, out[count])) return false;
            count++;
        }
        return true;
    }
};

bool readFile(Data &d, char *error, size_t errorLen) {
    // Mounts the card if nothing has yet (it isn't mounted at boot without the auto-import)
    if (!FileService::displayCardReady()) {
        snprintf(error, errorLen, "No SD card in the display.");
        return false;
    }
    if (FileService::displayCardBusy()) {  // the upload task reads the card: one user at a time
        snprintf(error, errorLen, "The display SD is busy with an upload. Try again after it.");
        return false;
    }
    File f = SD.open(SettingsBackup::PATH, FILE_READ);
    if (!f) {
        snprintf(error, errorLen, "No backup on the display SD.");
        return false;
    }
    JsonDocument doc;
    DeserializationError e = deserializeJson(doc, f);
    f.close();
    if (e) {
        snprintf(error, errorLen, "The backup can't be read (%s).", e.c_str());
        return false;
    }
    if (!doc["format"].is<int>() || doc["format"].as<int>() != FORMAT) {
        snprintf(error, errorLen, "The backup has another format (not %d).", FORMAT);
        return false;
    }

    memset(&d, 0, sizeof(d));
    Check c(error, errorLen);
    long n;
    if (doc["made_by"].is<const char *>()) {
        strncpy(d.madeBy, doc["made_by"].as<const char *>(), sizeof(d.madeBy) - 1);
    }

    JsonVariantConst m = doc["machine"];
    d.hasMachine = m.is<JsonObjectConst>();
    if (d.hasMachine) {
        if (c.integer(m["slot"], "machine slot", 1, MAX_MACHINES, n)) d.slot = (int)n - 1;
        c.text(m["name"], "machine name", d.name, sizeof(d.name));
        c.text(m["wifi"], "WiFi network", d.ssid, sizeof(d.ssid));
        c.text(m["address"], "FluidNC address", d.url, sizeof(d.url));
        if (c.integer(m["port"], "port", 1, 65535, n)) d.port = (uint16_t)n;
    }

    JsonVariantConst j = doc["jog"];
    c.steps(j["xy_steps"], "XY steps", d.jog.xySteps, d.jog.xyStepCount);
    c.steps(j["z_steps"], "Z steps", d.jog.zSteps, d.jog.zStepCount);
    c.number(j["xy_start"], "XY start step", 0.001f, 10000, d.jog.xyStep);
    c.number(j["z_start"], "Z start step", 0.001f, 10000, d.jog.zStep);
    if (c.integer(j["xy_feed"], "XY jog feed", 1, 20000, n)) d.jog.xyFeed = (int)n;
    if (c.integer(j["z_feed"], "Z jog feed", 1, 10000, n)) d.jog.zFeed = (int)n;
    if (c.integer(j["joystick_feed"], "joystick feed", 1, 20000, n)) d.jog.xyMaxFeed = (int)n;

    JsonVariantConst p = doc["probe"];
    if (c.integer(p["feed"], "probe feed", 1, 2000, n)) d.probe.feed = (int)n;
    if (c.integer(p["max_distance"], "probe distance", 1, 200, n)) d.probe.maxDistance = (int)n;
    c.number(p["back_off"], "probe back-off", 0, 100, d.probe.backOff);
    c.number(doc["laser_offset"]["x"], "laser offset X", -500, 500, d.laser.x);
    c.number(doc["laser_offset"]["y"], "laser offset Y", -500, 500, d.laser.y);

    JsonVariantConst s = doc["display"];
    if (c.integer(s["brightness"], "brightness", 5, 100, n)) d.display.brightness = (uint8_t)n;
    // classic's rule for the dimmed level (D58)
    d.display.dimBrightness = d.display.brightness / 4 < 5 ? 5 : d.display.brightness / 4;
    if (c.integer(s["dim_after_s"], "dim time", 0, 86400, n)) d.display.dimAfter = (uint32_t)n;
    if (c.integer(s["off_after_s"], "screen off time", 0, 86400, n)) d.display.offAfter = (uint32_t)n;
    if (c.integer(s["deep_sleep_after_s"], "deep sleep time", 0, 86400, n)) d.display.deepSleepAfter = (uint32_t)n;
    if (!s["rotate_180"].is<bool>()) c.fail("rotation", "is missing");
    d.display.rotate180 = s["rotate_180"].as<bool>();
    if (!doc["position_log"].is<bool>()) c.fail("position log", "is missing");
    d.positionLog = doc["position_log"].as<bool>();

    JsonArrayConst macros = doc["macros"].as<JsonArrayConst>();
    if (macros.isNull() || macros.size() != MacroService::SLOTS) {
        c.fail("macro list", "doesn't have 12 slots");
    } else {
        int i = 0;
        for (JsonVariantConst mv : macros) {
            MacroService::Macro &mac = d.macros[i++];
            const char *kind = mv["kind"].is<const char *>() ? mv["kind"].as<const char *>() : "";
            int k = -1;
            for (int t = 0; t < 3; t++) {
                if (strcmp(kind, KIND_NAMES[t]) == 0) k = t;
            }
            if (k < 0) {
                c.fail("macro kind", "is unknown");
                break;
            }
            mac.kind = (uint8_t)k;
            if (c.integer(mv["color"], "macro colour", 0, MacroService::COLORS - 1, n)) mac.color = (uint8_t)n;
            if (k != MacroService::KIND_EMPTY) {
                c.text(mv["name"], "macro name", mac.name, sizeof(mac.name));
                c.text(mv["text"], "macro text", mac.text, sizeof(mac.text));
                d.macroCount++;
            }
        }
    }
    return c.ok;
}

}  // namespace

SettingsBackup::Info SettingsBackup::describe() {
    Info info;
    memset(&info, 0, sizeof(info));
    static Data d;  // 2.5 KB; kept off the loop task's stack
    char error[120];
    if (!readFile(d, error, sizeof(error))) {
        info.present = strncmp(error, "No ", 3) != 0;
        snprintf(info.line, sizeof(info.line), "%s", error);
        return info;
    }
    info.present = info.ok = true;
    char machine[170];
    info.hasMachine = d.hasMachine;
    if (d.hasMachine) {
        MachineConfig stored;
        bool configured = SettingsService::machineInSlot(d.slot, stored);
        info.passwordKept = configured && strcmp(stored.ssid, d.ssid) == 0;
        snprintf(machine, sizeof(machine), "%s at %s", d.name[0] ? d.name : "a machine", d.url);
    } else {
        snprintf(machine, sizeof(machine), "no machine");
    }
    snprintf(info.line, sizeof(info.line), "Backup on the display SD: %s, %d macro%s%s%s.", machine, d.macroCount,
             d.macroCount == 1 ? "" : "s", d.madeBy[0] ? ", made by " : "", d.madeBy);
    return info;
}

bool SettingsBackup::backUp(char *error, size_t errorLen) {
    // Mounts the card if nothing has yet (it isn't mounted at boot without the auto-import)
    if (!FileService::displayCardReady()) {
        snprintf(error, errorLen, "No SD card in the display.");
        return false;
    }
    if (FileService::displayCardBusy()) {  // the upload task reads the card: one user at a time
        snprintf(error, errorLen, "The display SD is busy with an upload. Try again after it.");
        return false;
    }
    JsonDocument doc;
    doc["format"] = FORMAT;
    doc["made_by"] = Version::name();

    int slot = SettingsService::machineSlot();
    MachineConfig m;
    if (SettingsService::machineInSlot(slot, m)) {
        JsonObject o = doc["machine"].to<JsonObject>();
        o["slot"] = slot + 1;
        o["name"] = m.name;
        o["wifi"] = m.ssid;
        o["address"] = m.fluidnc_url;
        o["port"] = m.websocket_port;
    }

    SettingsService::Jog jog = SettingsService::jog();
    JsonObject j = doc["jog"].to<JsonObject>();
    JsonArray xy = j["xy_steps"].to<JsonArray>();
    for (int i = 0; i < jog.xyStepCount; i++) xy.add(jog.xySteps[i]);
    JsonArray z = j["z_steps"].to<JsonArray>();
    for (int i = 0; i < jog.zStepCount; i++) z.add(jog.zSteps[i]);
    j["xy_start"] = jog.xyStep;
    j["z_start"] = jog.zStep;
    j["xy_feed"] = jog.xyFeed;
    j["z_feed"] = jog.zFeed;
    j["joystick_feed"] = jog.xyMaxFeed;

    SettingsService::Probe probe = SettingsService::probe();
    JsonObject p = doc["probe"].to<JsonObject>();
    p["feed"] = probe.feed;
    p["max_distance"] = probe.maxDistance;
    p["back_off"] = probe.backOff;
    SettingsService::LaserOffset laser = SettingsService::laserOffset();
    JsonObject l = doc["laser_offset"].to<JsonObject>();
    l["x"] = laser.x;
    l["y"] = laser.y;

    SettingsService::Display display = SettingsService::display();
    JsonObject s = doc["display"].to<JsonObject>();
    s["brightness"] = display.brightness;
    s["dim_after_s"] = display.dimAfter;
    s["off_after_s"] = display.offAfter;
    s["deep_sleep_after_s"] = display.deepSleepAfter;
    s["rotate_180"] = display.rotate180;
    doc["position_log"] = SettingsService::positionLog();

    JsonArray macros = doc["macros"].to<JsonArray>();
    for (int i = 0; i < MacroService::SLOTS; i++) {
        const MacroService::Macro &mac = MacroService::get(i);
        JsonObject o = macros.add<JsonObject>();
        int kind = mac.kind <= MacroService::KIND_COMMAND ? mac.kind : 0;
        o["kind"] = KIND_NAMES[kind];
        o["color"] = mac.color;
        if (kind != MacroService::KIND_EMPTY) {
            o["name"] = mac.name;
            o["text"] = mac.text;
        }
    }

    // Written beside the old file, then swapped, so a failed write leaves the old backup
    if (!SD.exists("/lrt")) SD.mkdir("/lrt");
    File f = SD.open(TEMP_PATH, FILE_WRITE);
    if (!f) {
        snprintf(error, errorLen, "Can't write to the display SD.");
        return false;
    }
    size_t want = measureJsonPretty(doc);
    size_t wrote = serializeJsonPretty(doc, f);
    f.close();
    if (wrote != want || wrote == 0) {
        SD.remove(TEMP_PATH);
        snprintf(error, errorLen, "Writing the backup failed (display SD full?).");
        return false;
    }
    if (SD.exists(PATH)) SD.remove(PATH);
    if (!SD.rename(TEMP_PATH, PATH)) {
        snprintf(error, errorLen, "Writing the backup failed (rename).");
        return false;
    }
    return true;
}

bool SettingsBackup::restore(char *error, size_t errorLen) {
    static Data d;
    if (!readFile(d, error, errorLen)) return false;

    if (d.hasMachine) {
        MachineConfig m;
        bool configured = SettingsService::machineInSlot(d.slot, m);
        bool sameNetwork = configured && strcmp(m.ssid, d.ssid) == 0;
        strcpy(m.name, d.name);
        strcpy(m.ssid, d.ssid);
        strcpy(m.fluidnc_url, d.url);
        m.websocket_port = d.port;
        if (!sameNetwork) m.password[0] = '\0';  // not in the backup (D121)
        bool changed;
        SettingsService::saveMachine(d.slot, m, changed);
        SettingsService::useSlot(d.slot);
        SettingsService::saveJog(d.jog);  // stored with the machine in use
    }
    SettingsService::saveProbe(d.probe);
    SettingsService::saveLaserOffset(d.laser);
    SettingsService::saveDisplay(d.display);
    SettingsService::savePositionLog(d.positionLog);
    for (int i = 0; i < MacroService::SLOTS; i++) MacroService::set(i, d.macros[i]);
    MacroService::save();
    return true;
}
