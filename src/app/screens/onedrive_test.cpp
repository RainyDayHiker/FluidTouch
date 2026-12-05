#include "app/screens/onedrive_test.h"

#include "app/fonts.h"
#include "app/frame.h"
#include "app/widgets.h"
#include "services/onedrive_spike.h"
#include "ui/ui_theme.h"
#include <Arduino.h>
#include <string.h>

using namespace Widgets;

namespace {

const int LOG_LINES = 60;

lv_obj_t *root = nullptr;
lv_obj_t *logBox;  // scrolls, kept at its newest line
lv_obj_t *logLabel;
lv_obj_t *statusLabel;
lv_obj_t *codePanel;
lv_obj_t *uriLabel;
lv_obj_t *codeLabel;
lv_obj_t *qr;
lv_obj_t *startButton;
lv_obj_t *signOutButton;
lv_obj_t *backButton;

int shownLines = -1;
bool shownCode = false;
bool shownRunning = false;
char logText[OneDriveSpike::LINE_TEXT * LOG_LINES];

void onStart(lv_event_t *) {
    if (OneDriveSpike::running()) {
        OneDriveSpike::cancel();
        return;
    }
    const char *why = OneDriveSpike::reason();
    if (why) {
        Frame::notice(why);
        return;
    }
    OneDriveSpike::start();
    shownLines = -1;
}

void onSignOut(lv_event_t *) {
    OneDriveSpike::forget();
    Frame::notice("The kept sign-in is gone: the next Start asks for a code.");
    shownRunning = !shownRunning;  // refresh the status line
}

void onBack(lv_event_t *) {
    if (OneDriveSpike::running()) return;
    lv_obj_delete(root);
    root = nullptr;
}

void showLog() {
    int n = OneDriveSpike::lineCount();
    if (n == shownLines) return;
    shownLines = n;
    logText[0] = 0;
    size_t len = 0;
    for (int i = n > LOG_LINES ? n - LOG_LINES : 0; i < n; i++) {
        len += snprintf(logText + len, sizeof(logText) - len, "%s%s", len ? "\n" : "", OneDriveSpike::line(i));
        if (len >= sizeof(logText)) break;
    }
    setText(logLabel, n ? logText : "Start signs in to OneDrive, lists the app folder and downloads the largest file in it.");
    lv_obj_update_layout(logBox);
    lv_obj_scroll_to_y(logBox, LV_COORD_MAX, LV_ANIM_OFF);
}

}  // namespace

void OneDriveTest::open(lv_obj_t *parent) {
    if (root) return;
    root = lv_obj_create(parent);
    lv_obj_set_pos(root, 0, 0);
    lv_obj_set_size(root, 800, 360);
    lv_obj_set_style_bg_color(root, UITheme::BG_DARKER, 0);
    lv_obj_set_style_bg_opa(root, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(root, 0, 0);
    lv_obj_set_style_radius(root, 0, 0);
    lv_obj_set_style_pad_all(root, 0, 0);
    lv_obj_clear_flag(root, LV_OBJ_FLAG_SCROLLABLE);

    label(root, 12, 8, &lrt_font_20, UITheme::TEXT_LIGHT, "OneDrive test (spike S5)");
    statusLabel = label(root, 12, 36, &lrt_font_14, UITheme::TEXT_MEDIUM, "");
    lv_obj_set_width(statusLabel, 500);
    // Full width above the buttons; beside the code panel while it shows
    logBox = lv_obj_create(root);
    lv_obj_set_pos(logBox, 12, 60);
    lv_obj_set_size(logBox, 776, 226);
    lv_obj_set_style_bg_opa(logBox, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(logBox, 0, 0);
    lv_obj_set_style_pad_all(logBox, 0, 0);
    logLabel = label(logBox, 0, 0, &lrt_font_14, UITheme::TEXT_LIGHT, "");
    lv_obj_set_width(logLabel, 760);
    lv_label_set_long_mode(logLabel, LV_LABEL_LONG_WRAP);

    codePanel = lv_obj_create(root);
    lv_obj_set_pos(codePanel, 524, 8);
    lv_obj_set_size(codePanel, 268, 282);
    lv_obj_set_style_bg_color(codePanel, UITheme::BG_MEDIUM, 0);
    lv_obj_set_style_border_width(codePanel, 0, 0);
    lv_obj_set_style_pad_all(codePanel, 0, 0);
    lv_obj_clear_flag(codePanel, LV_OBJ_FLAG_SCROLLABLE);
    label(codePanel, 12, 8, &lrt_font_16, UITheme::TEXT_MEDIUM, "On a phone, go to");
    uriLabel = label(codePanel, 12, 30, &lrt_font_14, UITheme::TEXT_LIGHT, "");
    lv_obj_set_width(uriLabel, 244);
    lv_label_set_long_mode(uriLabel, LV_LABEL_LONG_WRAP);
    label(codePanel, 12, 72, &lrt_font_16, UITheme::TEXT_MEDIUM, "and enter");
    codeLabel = label(codePanel, 12, 94, &lrt_font_32, UITheme::TEXT_LIGHT, "");
    qr = lv_qrcode_create(codePanel);
    lv_qrcode_set_size(qr, 150);
    lv_qrcode_set_dark_color(qr, lv_color_black());
    lv_qrcode_set_light_color(qr, lv_color_white());
    lv_obj_set_pos(qr, 63, 128);
    lv_obj_set_style_border_color(qr, lv_color_white(), 0);
    lv_obj_set_style_border_width(qr, 4, 0);
    lv_obj_add_flag(codePanel, LV_OBJ_FLAG_HIDDEN);

    startButton = button(root, 524, 296, 92, 56, "Start", &lrt_font_16, onStart);
    signOutButton = button(root, 622, 296, 92, 56, "Sign out", &lrt_font_16, onSignOut);
    backButton = button(root, 720, 296, 72, 56, "Back", &lrt_font_16, onBack);

    shownLines = -1;
    shownCode = false;
    shownRunning = !OneDriveSpike::running();
    update();
}

void OneDriveTest::update() {
    if (!root) return;
    showLog();
    bool running = OneDriveSpike::running();
    if (running != shownRunning) {
        shownRunning = running;
        setText(lv_obj_get_child(startButton, 0), running ? "Cancel" : "Start");
        setEnabled(signOutButton, !running);
        setEnabled(backButton, !running);
        const char *why = OneDriveSpike::reason();
        setText(statusLabel, running ? "Running" : why ? why
                             : OneDriveSpike::signedIn() ? "A sign-in is kept: Start uses it."
                                                         : "No sign-in kept: Start asks for a code.");
    }
    bool code = OneDriveSpike::codeShown();
    if (code != shownCode) {
        shownCode = code;
        if (code) {
            setText(uriLabel, OneDriveSpike::verifyUri());
            setText(codeLabel, OneDriveSpike::userCode());
            const char *uri = OneDriveSpike::verifyUri();
            lv_qrcode_update(qr, uri, strlen(uri));
            lv_obj_remove_flag(codePanel, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(codePanel, LV_OBJ_FLAG_HIDDEN);
        }
        lv_obj_set_size(logBox, code ? 500 : 776, code ? 290 : 226);
        lv_obj_set_width(logLabel, code ? 484 : 760);
        shownLines = -1;
    }
}
