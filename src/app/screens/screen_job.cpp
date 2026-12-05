#include "app/screens/screens.h"
#include "app/fonts.h"
#include "app/frame.h"
#include "app/preview_canvas.h"
#include "app/screens/new_job_form.h"
#include "app/widgets.h"
#include "services/file_service.h"
#include "services/generators.h"
#include "services/job_service.h"
#include "services/machine_service.h"
#include "services/new_job_service.h"
#include "services/onedrive_service.h"
#include "services/outline_service.h"
#include "services/preview_service.h"
#include "services/transform_service.h"
#include "ui/ui_theme.h"
#include <Arduino.h>
#include <math.h>
#include <string.h>

// The Job screen (specs/03-screens.md section 3). Content area 800 x 360:
//
//   y   8..72   the chosen file; tapping it opens the file picker
//   y  80..284  the preview (specs/11-preview.md §4), x 8..648: the job drawn, with Fit in its
//               corner; or the download, analysis or transform with their bar, the upload, or
//               why there is none. Right of it, x 656..792, the transforms' strip (13 §1, D109)
//               with Outline in its sixth place (14 §1, D110)
//   y 296..352  the info line and warnings (§5), Use this job
//
// The picker and the transform's report cover the whole content area while open; a new job's
// form (new_job_form.cpp) covers the picker.

using namespace Widgets;

namespace {

const lv_font_t *const FONT_LARGE = &lrt_font_24;
const lv_font_t *const FONT_BIG = &lrt_font_20;
const lv_font_t *const FONT_MID = &lrt_font_18;
const lv_font_t *const FONT_SMALL = &lrt_font_14;

const lv_color_t COLOR_DELETE = LV_COLOR_MAKE(0x8B, 0x1E, 0x1E);
const int ROW_H = 52;

// File line and body
lv_obj_t *fileLine;
lv_obj_t *fileName;
lv_obj_t *fileDetail;
lv_obj_t *bodyError;
lv_obj_t *uploadGroup;
lv_obj_t *uploadText;
lv_obj_t *uploadBar;
lv_obj_t *useButton;

// The preview (specs/11-preview.md §2, §4, §5)
const int AREA_X = 8, AREA_Y = 80, AREA_W = 640, AREA_H = 204;
// The transforms' strip (specs/13-transforms.md §1): two columns of three
const int STRIP_X = 656, STRIP_W = 64, STRIP_H = 64, STRIP_GAP = 8, STRIP_ROW = 70;
lv_obj_t *rotLButton, *rotRButton, *flipHButton, *flipVButton, *undoButton, *outlineButton;
bool drawnOutline = false;  // the canvas was last drawn with the Outline view
// The report (13 §3)
lv_obj_t *reportDialog;
lv_obj_t *reportTitle;
lv_obj_t *reportText;
lv_obj_t *reportTable;
lv_obj_t *reportClose;   // Blocked: Close
lv_obj_t *reportCancel;  // Warnings: Cancel and Continue / Flip only
lv_obj_t *reportGo;
uint32_t shownReport = 0;
bool reportOutline = false;  // the dialog shows the outline's report (14 §1), not a transform's
lv_obj_t *previewFrame;
PreviewCanvas previewCanvas;
bool canvasOk = false;
uint32_t drawnGeneration = 0;
lv_obj_t *fitButton;
lv_obj_t *previewGroup;
lv_obj_t *previewText;
lv_obj_t *previewBar;
lv_obj_t *previewInfo;  // in the preview area when there is no picture: why
lv_obj_t *retryButton;
lv_obj_t *infoLine;
lv_obj_t *warnLine;

// Picker
lv_obj_t *picker;
lv_obj_t *cardButtons[4];  // Controller SD, Display SD, OneDrive (05 §7), New job (10 §3)
const int ONEDRIVE_CARD = 2;
const int NEW_JOB_CARD = 3;
bool pickerNew = false;    // the New job card is shown
bool pickerDrive = false;  // the OneDrive card is shown
uint32_t driveShown = 0;   // what the OneDrive card was last built from (driveKey())
int driveDelete = -1;      // the OneDrive entry the delete dialog asks about
lv_obj_t *newJobReason;    // why the generators are greyed out
lv_obj_t *newJobRows[4];
int newJobRowCount = 0;
lv_obj_t *pathLabel;
lv_obj_t *upButton;
lv_obj_t *listBox;
lv_obj_t *listStatus;
FileService::Card pickerCard = FileService::CARD_CONTROLLER;
char folders[2][FileService::PATH_LEN] = {"/sd", "/"};  // last folder used, per card
uint32_t shownGeneration = 0;
bool pickerWaiting = false;  // a listing was asked for and has not been shown

// Dialogs
lv_obj_t *deleteDialog;
lv_obj_t *deleteText;
char deletePath[FileService::PATH_LEN];
lv_obj_t *replaceDialog;
lv_obj_t *replaceText;

const char *cardName(FileService::Card card) { return card == FileService::CARD_CONTROLLER ? "Controller SD" : "Display SD"; }

// "/sd/jobs/x.gcode" -> "/jobs", for showing; the display SD's paths as they are
void shownFolder(char *out, int outLen, FileService::Card card, const char *path, bool isFile) {
    char folder[FileService::PATH_LEN];
    if (isFile) {
        FileService::parent(folder, sizeof(folder), card, path);
    } else {
        strncpy(folder, path, sizeof(folder) - 1);
        folder[sizeof(folder) - 1] = '\0';
    }
    const char *shown = folder;
    if (card == FileService::CARD_CONTROLLER && strncmp(folder, "/sd", 3) == 0) shown = folder + 3;
    snprintf(out, outLen, "%s", shown[0] ? shown : "/");
}

// --- Picker ------------------------------------------------------------------------

void listFolder(FileService::Card card, const char *folder) {
    pickerCard = card;
    strncpy(folders[card], folder, FileService::PATH_LEN - 1);
    FileService::list(card, folder);
    pickerWaiting = true;
    lv_obj_clean(listBox);
    listStatus = label(listBox, 0, 0, FONT_MID, UITheme::TEXT_MEDIUM, "Loading...");
}

void showCardButtons() {
    int selected = pickerNew ? NEW_JOB_CARD : pickerDrive ? ONEDRIVE_CARD : (int)pickerCard;
    for (int i = 0; i < 4; i++) {
        setButtonColor(cardButtons[i], i == selected ? UITheme::ACCENT_PRIMARY : UITheme::BG_BUTTON);
    }
    if (pickerNew || pickerDrive) {
        lv_obj_add_flag(pathLabel, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(upButton, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_clear_flag(pathLabel, LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(upButton, LV_OBJ_FLAG_HIDDEN);
    }
}

// --- New job (specs/10-new-jobs.md §3) ---------------------------------------------------

void onGeneratorClicked(lv_event_t *e) {
    const char *why = NewJobService::reason();
    if (why) {
        Frame::notice(why);
        return;
    }
    NewJobForm::open((int)(intptr_t)lv_event_get_user_data(e));
}

// One row a generator: its title and description, from the library
void showNewJobs() {
    pickerWaiting = false;
    lv_obj_clean(listBox);
    listStatus = nullptr;
    newJobReason = label(listBox, 0, 0, FONT_MID, UITheme::UI_WARNING, "");
    lv_obj_set_width(newJobReason, 770);
    lv_label_set_long_mode(newJobReason, LV_LABEL_LONG_WRAP);
    newJobRowCount = 0;
    for (int i = 0; i < Generators::count() && i < (int)(sizeof(newJobRows) / sizeof(newJobRows[0])); i++) {
        const Generators::Generator &g = Generators::at(i);
        lv_obj_t *b = button(listBox, 0, 0, 770, 84, "", FONT_BIG, onGeneratorClicked, (void *)(intptr_t)i);
        lv_obj_t *t = lv_obj_get_child(b, 0);
        setText(t, g.title());
        lv_obj_align(t, LV_ALIGN_TOP_LEFT, 12, 8);
        lv_obj_t *d = lv_label_create(b);
        lv_obj_set_style_text_font(d, FONT_SMALL, 0);
        lv_obj_set_style_text_color(d, UITheme::TEXT_MEDIUM, 0);
        lv_obj_set_width(d, 740);
        lv_label_set_long_mode(d, LV_LABEL_LONG_WRAP);
        setText(d, g.description());
        lv_obj_align(d, LV_ALIGN_TOP_LEFT, 12, 38);
        newJobRows[newJobRowCount++] = b;
    }
}

// Greyed out with the reason while a job runs, or with no display SD (§3)
void updateNewJobs() {
    const char *why = NewJobService::reason();
    // Only the picker's own reasons: the busy ones are said when a row is tapped
    bool blocking = why && (MachineService::jobActive() || JobService::active() || !FileService::displayCardReady());
    setText(newJobReason, blocking ? why : "");
    if (blocking) {
        lv_obj_clear_flag(newJobReason, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(newJobReason, LV_OBJ_FLAG_HIDDEN);
    }
    for (int i = 0; i < newJobRowCount; i++) setEnabled(newJobRows[i], !blocking);
}

// --- OneDrive (specs/05-file-workflow.md §7) ------------------------------------------------

void onDriveSignIn(lv_event_t *) {
    if (!OneDriveService::signIn()) {
        const char *why = OneDriveService::reason();
        Frame::notice(why ? why : "The sign-in could not start.");
    }
}

void onDriveCancel(lv_event_t *) { OneDriveService::cancelSignIn(); }

void onDriveRetry(lv_event_t *) {
    if (!OneDriveService::list()) {
        const char *why = OneDriveService::reason();
        if (why) Frame::notice(why);
    }
}

void onDriveRowClicked(lv_event_t *e) {
    int index = (int)(intptr_t)lv_event_get_user_data(e);
    if (OneDriveService::download(index)) {
        lv_obj_add_flag(picker, LV_OBJ_FLAG_HIDDEN);
        return;
    }
    const char *why = OneDriveService::takeNotice();
    if (!why) why = OneDriveService::reason();
    if (why) Frame::notice(why);}

void onDriveTrashClicked(lv_event_t *e) {
    if (MachineService::jobActive()) {
        Frame::notice("Not while a job runs.");
        return;
    }
    int index = (int)(intptr_t)lv_event_get_user_data(e);
    if (index < 0 || index >= OneDriveService::count()) return;
    driveDelete = index;
    char text[200];
    snprintf(text, sizeof(text), "Delete %s from OneDrive?", OneDriveService::entry(index).name);
    setText(deleteText, text);
    showDialog(deleteDialog, true);
}

// "just now", "5 min ago", "3 h ago", "1 day ago", "12 days ago"; empty when unknown
void formatAge(char *out, size_t len, int32_t seconds) {
    if (seconds < 0) {
        out[0] = 0;
    } else if (seconds < 60) {
        snprintf(out, len, "just now");
    } else if (seconds < 3600) {
        snprintf(out, len, "%ld min ago", (long)(seconds / 60));
    } else if (seconds < 86400) {
        snprintf(out, len, "%ld h ago", (long)(seconds / 3600));
    } else {
        long days = seconds / 86400;
        snprintf(out, len, "%ld day%s ago", days, days == 1 ? "" : "s");
    }
}

void driveRow(int index, const OneDriveService::Entry &entry, bool allowDelete) {
    lv_obj_t *row = lv_obj_create(listBox);
    lv_obj_set_size(row, lv_pct(100), ROW_H);
    lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(row, 0, 0);
    lv_obj_set_style_pad_all(row, 0, 0);
    lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(row, LV_OBJ_FLAG_CLICKABLE);
    int width = 770 - (allowDelete ? 72 : 0);
    lv_obj_t *b = button(row, 0, 0, width, ROW_H, "", FONT_MID, onDriveRowClicked, (void *)(intptr_t)index);
    lv_obj_t *name = lv_obj_get_child(b, 0);
    setText(name, entry.name);
    lv_obj_set_width(name, width - 230);
    lv_label_set_long_mode(name, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_align(name, LV_TEXT_ALIGN_LEFT, 0);
    lv_obj_align(name, LV_ALIGN_LEFT_MID, 12, 0);
    char size[16], age[24], text[48];
    formatSize(size, sizeof(size), entry.size);
    formatAge(age, sizeof(age), entry.age);
    snprintf(text, sizeof(text), "%s     %s", size, age);
    lv_obj_t *detail = lv_label_create(b);
    lv_label_set_text(detail, text);
    lv_obj_set_style_text_font(detail, FONT_SMALL, 0);
    lv_obj_set_style_text_color(detail, UITheme::FILE_SIZE_TEXT, 0);
    lv_obj_align(detail, LV_ALIGN_RIGHT_MID, -12, 0);
    if (allowDelete) {
        lv_obj_t *t = button(row, width + 8, 0, 64, ROW_H, LV_SYMBOL_TRASH, FONT_MID, onDriveTrashClicked,
                             (void *)(intptr_t)index);
        setButtonColor(t, COLOR_DELETE);
    }
}

// A free-standing block in the list's column: text that wraps, and its button below
lv_obj_t *driveText(const char *text, lv_color_t color) {
    lv_obj_t *l = label(listBox, 0, 0, FONT_MID, color, text);
    lv_obj_set_width(l, 770);
    lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP);
    return l;
}

// The code to enter on a phone, as in S5: the address, the code large, a QR code of the address
void driveCodePanel() {
    lv_obj_t *panel = lv_obj_create(listBox);
    lv_obj_set_size(panel, 770, 230);
    lv_obj_set_style_bg_color(panel, UITheme::BG_MEDIUM, 0);
    lv_obj_set_style_border_width(panel, 0, 0);
    lv_obj_set_style_pad_all(panel, 0, 0);
    lv_obj_clear_flag(panel, LV_OBJ_FLAG_SCROLLABLE);
    const char *code = OneDriveService::userCode();
    if (!code[0]) {
        label(panel, 16, 16, FONT_MID, UITheme::TEXT_MEDIUM, "Asking Microsoft for a code...");
    } else {
        label(panel, 16, 16, FONT_MID, UITheme::TEXT_MEDIUM, "On a phone or a computer, go to");
        label(panel, 16, 44, FONT_BIG, UITheme::TEXT_LIGHT, OneDriveService::verifyUri());
        label(panel, 16, 84, FONT_MID, UITheme::TEXT_MEDIUM, "and enter the code");
        label(panel, 16, 112, &lrt_font_32, UITheme::TEXT_LIGHT, code);
        label(panel, 16, 160, FONT_SMALL, UITheme::TEXT_MEDIUM,
              "Then allow LowRider Touch to see its own OneDrive folder.\nThe list follows here.");
        lv_obj_t *qr = lv_qrcode_create(panel);
        lv_qrcode_set_size(qr, 190);
        lv_qrcode_set_dark_color(qr, lv_color_black());
        lv_qrcode_set_light_color(qr, lv_color_white());
        lv_obj_set_style_border_color(qr, lv_color_white(), 0);
        lv_obj_set_style_border_width(qr, 6, 0);
        lv_obj_set_pos(qr, 560, 14);
        const char *uri = OneDriveService::verifyUri();
        lv_qrcode_update(qr, uri, strlen(uri));
    }
    button(listBox, 0, 0, 200, 52, "Cancel", FONT_MID, onDriveCancel);
}

// What the card shows depends on these; it is built again when they change
uint32_t driveKey() {
    return (uint32_t)OneDriveService::auth() | (uint32_t)OneDriveService::listState() << 2 |
           (uint32_t)MachineService::jobActive() << 4 | OneDriveService::listGeneration() << 5;
}

void showDrive() {
    pickerWaiting = false;
    driveShown = driveKey();
    lv_obj_clean(listBox);
    listStatus = nullptr;
    switch (OneDriveService::auth()) {
    case OneDriveService::SIGNED_OUT: {
        const char *error = OneDriveService::signInError();
        if (error[0]) driveText(error, UITheme::UI_WARNING);
        driveText("Sign in to OneDrive to see the files saved to OneDrive\\Apps\\LowRider Touch.", UITheme::TEXT_LIGHT);
        button(listBox, 0, 0, 200, 52, "Sign in", FONT_MID, onDriveSignIn);
        return;
    }
    case OneDriveService::SIGNING_IN:
        driveCodePanel();
        return;
    case OneDriveService::SIGNED_IN:
        break;
    }
    switch (OneDriveService::listState()) {
    case OneDriveService::LIST_IDLE:
    case OneDriveService::LIST_LOADING:
        listStatus = driveText("Loading the list...", UITheme::TEXT_MEDIUM);
        return;
    case OneDriveService::LIST_FAILED:
        listStatus = driveText(OneDriveService::listError(), UITheme::STATE_ALARM);
        button(listBox, 0, 0, 200, 52, "Try again", FONT_MID, onDriveRetry);
        return;
    case OneDriveService::LIST_READY:
        break;
    }
    if (OneDriveService::count() == 0) {
        listStatus = driveText("No G-code files in OneDrive\\Apps\\LowRider Touch yet.", UITheme::TEXT_MEDIUM);
        return;
    }
    bool allowDelete = !MachineService::jobActive();
    for (int i = 0; i < OneDriveService::count(); i++) driveRow(i, OneDriveService::entry(i), allowDelete);
    if (OneDriveService::truncated()) {
        label(listBox, 0, 0, FONT_SMALL, UITheme::TEXT_MEDIUM, "More files than can be shown; the oldest are left out.");
    }
}

// Shown afresh each time the card is opened (§7)
void openDrive() {
    OneDriveService::list();
    showDrive();
}

void onRowClicked(lv_event_t *e) {
    int index = (int)(intptr_t)lv_event_get_user_data(e);
    if (index < 0 || index >= FileService::count()) return;
    const FileService::Entry &entry = FileService::entry(index);
    if (entry.dir) {
        char path[FileService::PATH_LEN];
        FileService::join(path, sizeof(path), FileService::listFolder(), entry.name);
        listFolder(pickerCard, path);
        return;
    }
    JobService::choose(pickerCard, FileService::listFolder(), entry);
    lv_obj_add_flag(picker, LV_OBJ_FLAG_HIDDEN);
}

void onTrashClicked(lv_event_t *e) {
    if (MachineService::jobActive()) {
        Frame::notice("Not while a job runs.");
        return;
    }
    int index = (int)(intptr_t)lv_event_get_user_data(e);
    if (index < 0 || index >= FileService::count()) return;
    const FileService::Entry &entry = FileService::entry(index);
    FileService::join(deletePath, sizeof(deletePath), FileService::listFolder(), entry.name);
    char text[200];
    snprintf(text, sizeof(text), "Delete %s from the %s?", entry.name,
             pickerCard == FileService::CARD_CONTROLLER ? "controller's SD" : "display's SD");
    setText(deleteText, text);
    showDialog(deleteDialog, true);
}

void onDeleteConfirmed(lv_event_t *) {
    showDialog(deleteDialog, false);
    if (pickerDrive) {
        if (!OneDriveService::remove(driveDelete)) {
            const char *why = OneDriveService::reason();
            Frame::notice(why ? why : "The file could not be deleted.");
        }
        return;
    }
    JobService::forget(pickerCard, deletePath);
    if (FileService::remove(pickerCard, deletePath)) {
        pickerWaiting = true;
    } else {
        Frame::notice(FileService::listError());
    }
}

void onDeleteCancelled(lv_event_t *) { showDialog(deleteDialog, false); }

lv_obj_t *makeRow(int index, const FileService::Entry &entry, bool allowDelete) {
    lv_obj_t *row = lv_obj_create(listBox);
    lv_obj_set_size(row, lv_pct(100), ROW_H);
    lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(row, 0, 0);
    lv_obj_set_style_pad_all(row, 0, 0);
    lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(row, LV_OBJ_FLAG_CLICKABLE);

    bool trash = !entry.dir && allowDelete;
    int width = 770 - (trash ? 72 : 0);
    char text[FileService::NAME_LEN + 8];
    snprintf(text, sizeof(text), "%s%s", entry.dir ? LV_SYMBOL_DIRECTORY "  " : "", entry.name);
    lv_obj_t *b = button(row, 0, 0, width, ROW_H, "", FONT_MID, onRowClicked, (void *)(intptr_t)index);
    lv_obj_t *name = lv_obj_get_child(b, 0);
    setText(name, text);  // through AppText: names may not be valid UTF-8
    lv_obj_set_width(name, width - 140);
    lv_label_set_long_mode(name, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_align(name, LV_TEXT_ALIGN_LEFT, 0);
    lv_obj_align(name, LV_ALIGN_LEFT_MID, 12, 0);
    if (!entry.dir) {
        char size[16];
        formatSize(size, sizeof(size), entry.size);
        lv_obj_t *sizeLabel = lv_label_create(b);
        lv_label_set_text(sizeLabel, size);
        lv_obj_set_style_text_font(sizeLabel, FONT_SMALL, 0);
        lv_obj_set_style_text_color(sizeLabel, UITheme::FILE_SIZE_TEXT, 0);
        lv_obj_align(sizeLabel, LV_ALIGN_RIGHT_MID, -12, 0);
    }
    if (trash) {
        lv_obj_t *t = button(row, width + 8, 0, 64, ROW_H, LV_SYMBOL_TRASH, FONT_MID, onTrashClicked,
                             (void *)(intptr_t)index);
        setButtonColor(t, COLOR_DELETE);
    }
    return row;
}

void showListing() {
    shownGeneration = FileService::listGeneration();
    pickerWaiting = false;
    lv_obj_clean(listBox);
    listStatus = nullptr;
    if (FileService::listState() == FileService::LIST_FAILED) {
        listStatus = label(listBox, 0, 0, FONT_MID, UITheme::STATE_ALARM, FileService::listError());
        return;
    }
    if (FileService::count() == 0) {
        listStatus = label(listBox, 0, 0, FONT_MID, UITheme::TEXT_MEDIUM, "No G-code files or folders here.");
        return;
    }
    bool allowDelete = !MachineService::jobActive();
    for (int i = 0; i < FileService::count(); i++) makeRow(i, FileService::entry(i), allowDelete);
    if (FileService::truncated()) {
        label(listBox, 0, 0, FONT_SMALL, UITheme::TEXT_MEDIUM, "More files than can be shown; the rest are left out.");
    }
}

void onFileLineClicked(lv_event_t *) {
    lv_obj_clear_flag(picker, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(picker);
    // Opens on what was used last: New job, or a card and its folder (D114)
    showCardButtons();
    if (pickerNew) {
        showNewJobs();
        updateNewJobs();
        return;
    }
    if (pickerDrive) {
        openDrive();
        return;
    }
    listFolder(pickerCard, folders[pickerCard]);
}

void onCardClicked(lv_event_t *e) {
    int index = (int)(intptr_t)lv_event_get_user_data(e);
    pickerNew = index == NEW_JOB_CARD;
    pickerDrive = index == ONEDRIVE_CARD;
    if (pickerNew) {
        showCardButtons();
        showNewJobs();
        updateNewJobs();
        return;
    }
    if (pickerDrive) {
        showCardButtons();
        openDrive();
        return;
    }
    FileService::Card card = (FileService::Card)index;
    pickerCard = card;
    showCardButtons();
    listFolder(card, folders[card]);
}

void onUpClicked(lv_event_t *) {
    char up[FileService::PATH_LEN];
    FileService::parent(up, sizeof(up), pickerCard, folders[pickerCard]);
    listFolder(pickerCard, up);
}

void onCloseClicked(lv_event_t *) { lv_obj_add_flag(picker, LV_OBJ_FLAG_HIDDEN); }

void updatePicker() {
    if (lv_obj_has_flag(picker, LV_OBJ_FLAG_HIDDEN)) return;
    if (pickerNew) {
        updateNewJobs();
        return;
    }
    if (pickerDrive) {
        if (driveKey() != driveShown) showDrive();
        return;
    }
    char shown[FileService::PATH_LEN];
    shownFolder(shown, sizeof(shown), pickerCard, folders[pickerCard], false);
    setText(pathLabel, shown);
    setEnabled(upButton, strcmp(folders[pickerCard], FileService::root(pickerCard)) != 0);
    if (pickerWaiting && FileService::listCard() == pickerCard &&
        FileService::listGeneration() != shownGeneration &&
        (FileService::listState() == FileService::LIST_READY || FileService::listState() == FileService::LIST_FAILED)) {
        showListing();
    }
}

// --- Use this job ---------------------------------------------------------------------

void onUseClicked(lv_event_t *) {
    if (MachineService::jobActive()) {
        Frame::notice("Not while a job runs.");
        return;
    }
    if (OutlineService::on()) {
        // Run outline (14 §2)
        const char *why = OutlineService::runReason();
        if (why) {
            Frame::notice(why);
            return;
        }
        OutlineService::run();
        return;
    }
    JobService::use();
}

void onCancelUpload(lv_event_t *) {
    OutlineService::State os = OutlineService::state();
    if (os == OutlineService::WRITING || os == OutlineService::UPLOADING) {
        OutlineService::cancel();
    } else {
        JobService::cancelUse();
    }
}
void onCancelPreview(lv_event_t *) {
    if (TransformService::state() != TransformService::IDLE) {
        TransformService::cancel();
    } else {
        PreviewService::cancel();
    }
}

// --- Transforms (specs/13-transforms.md) -----------------------------------------------------

void show(lv_obj_t *o, bool visible);

void onTransformClicked(lv_event_t *e) {
    TransformService::Kind kind = (TransformService::Kind)(intptr_t)lv_event_get_user_data(e);
    const char *why = TransformService::busyReason();
    if (why) {
        Frame::notice(why);
        return;
    }
    TransformService::start(kind);
}

void onUndoClicked(lv_event_t *) {
    if (!TransformService::canUndo()) {
        const char *why = TransformService::busyReason();
        Frame::notice(why ? why : "Nothing to undo.");
        return;
    }
    TransformService::undo();
}

void onReportGo(lv_event_t *) {
    if (reportOutline) {
        OutlineService::proceed();
    } else {
        TransformService::proceed();
    }
}

void onReportClose(lv_event_t *) {
    if (reportOutline) {
        OutlineService::discard();
    } else {
        TransformService::discard();
    }
}

void onOutlineClicked(lv_event_t *) {
    if (!OutlineService::on()) {
        const char *why = OutlineService::busyReason();
        if (why) {
            Frame::notice(why);
            return;
        }
    }
    OutlineService::toggle();
}

// The rows of the report's table, from the transform's report or the outline's
void fillRows(int n, const TransformService::Item &(*itemAt)(int), uint32_t more) {
    char text[64];
    lv_table_set_row_count(reportTable, (uint32_t)(n + 1 + (more ? 1 : 0)));
    lv_table_set_cell_value(reportTable, 0, 0, "Line");
    lv_table_set_cell_value(reportTable, 0, 1, "Code");
    lv_table_set_cell_value(reportTable, 0, 2, "Reason");
    for (int i = 0; i < n; i++) {
        const TransformService::Item &it = itemAt(i);
        char line[16];
        snprintf(line, sizeof(line), "%lu", (unsigned long)it.line);
        lv_table_set_cell_value(reportTable, i + 1, 0, line);
        lv_table_set_cell_value(reportTable, i + 1, 1, it.code);
        lv_table_set_cell_value(reportTable, i + 1, 2, it.reason);
    }
    if (more) {
        snprintf(text, sizeof(text), "and %lu more\xE2\x80\xA6", (unsigned long)more);
        lv_table_set_cell_value(reportTable, n + 1, 0, "");
        lv_table_set_cell_value(reportTable, n + 1, 1, "");
        lv_table_set_cell_value(reportTable, n + 1, 2, text);
    }
    lv_obj_scroll_to_y(reportTable, 0, LV_ANIM_OFF);
}

// "Can't make an outline check" and its list, or the confirm (14 §1)
void fillOutlineReport() {
    bool blocked = OutlineService::state() == OutlineService::BLOCKED;
    setText(reportTitle, blocked ? "Can't make an outline check" : "Outline check: please confirm");
    setText(reportText, blocked ? "The file contains G-code that would put the outline in the wrong place:"
                                : "The outline may not match the cut:");
    fillRows(OutlineService::itemCount(), OutlineService::item, 0);
    show(reportClose, blocked);
    show(reportCancel, !blocked);
    show(reportGo, !blocked);
    lv_label_set_text(lv_obj_get_child(reportGo, 0), "Show outline");
}

// "Can't rotate this file" and its list, or the confirm (13 §3)
void fillReport() {
    TransformService::State st = TransformService::state();
    bool blocked = st == TransformService::BLOCKED;
    TransformService::Kind k = TransformService::kind();
    bool flip = k == TransformService::FLIP_H || k == TransformService::FLIP_V;
    char text[200];
    if (blocked) {
        setText(reportTitle, flip ? "Can't flip this file" : "Can't rotate this file");
        snprintf(text, sizeof(text), "%s was not applied. The file contains G-code that can't be %s safely:",
                 TransformService::title(k), flip ? "flipped" : "rotated");
    } else {
        snprintf(text, sizeof(text), "%s: please confirm", TransformService::title(k));
        setText(reportTitle, text);
        snprintf(text, sizeof(text), "%s", TransformService::hasChoice()
                                             ? "Flipping changes how the bit meets the material:"
                                             : "The result is right only if these assumptions hold:");
    }
    setText(reportText, text);
    fillRows(TransformService::itemCount(), TransformService::item, TransformService::omitted());
    show(reportClose, blocked);
    show(reportCancel, !blocked);
    show(reportGo, !blocked);
    lv_label_set_text(lv_obj_get_child(reportGo, 0), TransformService::hasChoice() ? "Flip only" : "Continue");
}

void updateTransforms() {
    TransformService::State st = TransformService::state();
    OutlineService::State os = OutlineService::state();
    bool outlineReport = os == OutlineService::BLOCKED || os == OutlineService::CONFIRM;
    bool report = outlineReport || st == TransformService::BLOCKED || st == TransformService::CONFIRM;
    // Each report's generation in its own half, so a new one of either fills the dialog
    uint32_t gen = outlineReport ? 0x80000000u | OutlineService::reportGeneration() : TransformService::reportGeneration();
    if (report && gen != shownReport) {
        shownReport = gen;
        reportOutline = outlineReport;
        if (outlineReport) {
            fillOutlineReport();
        } else {
            fillReport();
        }
    }
    bool shown = !lv_obj_has_flag(lv_obj_get_parent(reportDialog), LV_OBJ_FLAG_HIDDEN);
    if (report != shown) showDialog(reportDialog, report);

    // Greyed out only during a job (S3, D38); Undo also with no step
    bool job = MachineService::jobActive() || JobService::active();
    for (lv_obj_t *b : {rotLButton, rotRButton, flipHButton, flipVButton}) setEnabled(b, !job);
    setEnabled(undoButton, !job && TransformService::undoable());
    // Outline works during a job too (14 §1); lit while on
    setButtonColor(outlineButton, OutlineService::on() ? UITheme::ACCENT_PRIMARY : UITheme::BG_BUTTON);
    const char *notice = OutlineService::takeNotice();
    if (notice) Frame::notice(notice);
}
void onRetryPreview(lv_event_t *) { PreviewService::retry(); }
void onReplace(lv_event_t *) { JobService::replace(true); }
void onKeep(lv_event_t *) { JobService::replace(false); }

// --- The preview's download and analysis ---------------------------------------------------

// A length for the info line: whole mm when it is one, else a tenth; inches to a hundredth
void formatLength(char *out, size_t outLen, double mm, bool inch) {
    if (inch) {
        snprintf(out, outLen, "%.2f", mm / 25.4);
    } else if (fabs(mm - round(mm)) < 0.05) {
        snprintf(out, outLen, "%.0f", mm);
    } else {
        snprintf(out, outLen, "%.1f", mm);
    }
    if (strcmp(out, "-0") == 0) snprintf(out, outLen, "0");
}

// "~2h10", "~25 min", "~1 min"; "+" when the estimate is short of some moves' time
void formatEstimate(char *out, size_t outLen, double seconds, bool incomplete) {
    long minutes = lround(seconds / 60.0);
    if (minutes < 1) minutes = 1;
    if (minutes >= 60) {
        snprintf(out, outLen, "~%ldh%02ld%s", minutes / 60, minutes % 60, incomplete ? "+" : "");
    } else {
        snprintf(out, outLen, "~%ld min%s", minutes, incomplete ? "+" : "");
    }
}

// "460 x 824 mm   Z -19..15   T2   90 ops   ~2h10"
void formatInfo(char *out, size_t outLen, const PreviewService::Summary &r) {
    char a[16], b[16];
    size_t n = 0;
    auto add = [&](const char *text) {
        int w = snprintf(out + n, outLen - n, "%s%s", n ? "   " : "", text);
        if (w > 0) n = n + (size_t)w < outLen ? n + (size_t)w : outLen - 1;
    };
    out[0] = '\0';
    char part[48];
    if (r.hasJob) {
        formatLength(a, sizeof(a), r.jobMaxX - r.jobMinX, r.inch);
        formatLength(b, sizeof(b), r.jobMaxY - r.jobMinY, r.inch);
        snprintf(part, sizeof(part), "%s x %s %s", a, b, r.inch ? "in" : "mm");
        add(part);
    }
    if (r.hasZ) {
        formatLength(a, sizeof(a), r.zMin, r.inch);
        formatLength(b, sizeof(b), r.zMax, r.inch);
        snprintf(part, sizeof(part), "Z %s..%s", a, b);
        add(part);
    }
    if (r.tools[0]) add(r.tools);
    if (r.ops >= 0) {
        snprintf(part, sizeof(part), "%d op%s", r.ops, r.ops == 1 ? "" : "s");
        add(part);
    }
    if (r.moves) {
        // With the probes', homings' and prompts' allowances (D101, D102)
        formatEstimate(part, sizeof(part), r.estimateSeconds + r.allowanceSeconds, r.estimateIncomplete);
        add(part);
    }
}

// The preview's own warnings (P3, D82)
void formatWarnings(char *out, size_t outLen, const PreviewService::Summary &r) {
    out[0] = '\0';
    size_t n = 0;
    auto add = [&](const char *text) {
        int w = snprintf(out + n, outLen - n, "%s%s", n ? ";  " : "", text);
        if (w > 0) n = n + (size_t)w < outLen ? n + (size_t)w : outLen - 1;
    };
    char part[48];
    if (r.shownPercent < 100) {
        snprintf(part, sizeof(part), "Preview shows the first %u%% of the job", (unsigned)r.shownPercent);
        add(part);
    }
    if (r.unitsMixed) add("Mixed units");
    if (r.unitsAssumed) add("Units assumed: mm");
    if (r.skipped) add("Some moves had an unknown position and aren't drawn");
}

void show(lv_obj_t *o, bool visible) {
    if (visible) {
        lv_obj_clear_flag(o, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
    }
}

void onFitClicked(lv_event_t *) {
    previewCanvas.fit();
    previewCanvas.draw();
}

// The preview area and the info line. `chosen`: a job is chosen; `uploading`: the upload's bar
// has the area
void updatePreview(bool chosen, bool uploading) {
    PreviewService::State s = chosen ? PreviewService::state() : PreviewService::NONE;
    TransformService::State ts = TransformService::state();
    bool transforming = ts == TransformService::CHECKING || ts == TransformService::APPLYING ||
                        (ts == TransformService::ANALYSING && s != PreviewService::READY);
    bool running = !uploading && (transforming || s == PreviewService::FETCHING || s == PreviewService::ANALYSING);
    if (running && transforming) {
        // The transform's name and one bar over its passes (13 §2)
        static const char *const verbs[4] = {"Rotating 90\xC2\xB0 CCW...", "Rotating 90\xC2\xB0 CW...", "Flipping horizontally...",
                                             "Flipping vertically..."};
        setText(previewText, TransformService::makingStep() ? verbs[TransformService::kind()]
                                                            : "Analysing the job for the preview...");
        lv_bar_set_value(previewBar, (int32_t)(TransformService::progress() * 1000), LV_ANIM_OFF);
    } else if (running) {
        setText(previewText, s == PreviewService::FETCHING ? "Downloading from the controller for the preview..."
                                                           : "Analysing the job for the preview...");
        lv_bar_set_value(previewBar, (int32_t)(PreviewService::progress() * 1000), LV_ANIM_OFF);
    }
    show(previewGroup, running);

    const PreviewService::Summary &r = PreviewService::summary();
    bool ready = s == PreviewService::READY && PreviewService::segments();
    bool picture = ready && r.hasJob && canvasOk;
    if (picture && PreviewService::readyGeneration() != drawnGeneration) {
        drawnGeneration = PreviewService::readyGeneration();
        drawnOutline = OutlineService::on();
        previewCanvas.setOutline(drawnOutline);
        previewCanvas.fit();
        previewCanvas.draw();
        Serial.printf("JobScreen: preview drawn in %lu ms\n", (unsigned long)previewCanvas.lastDrawMs());
    } else if (picture && OutlineService::on() != drawnOutline) {
        // The Outline view on or off: the same view, drawn again (14 §1)
        drawnOutline = OutlineService::on();
        previewCanvas.setOutline(drawnOutline);
        previewCanvas.draw();
        Serial.printf("JobScreen: outline %s, drawn in %lu ms\n", drawnOutline ? "on" : "off",
                      (unsigned long)previewCanvas.lastDrawMs());
    }
    if (canvasOk) show(previewCanvas.object(), picture && !uploading && !running);
    show(fitButton, picture && !uploading && !running);

    char text[200] = "";
    bool problem = false;
    bool retry = false;
    switch (s) {
        case PreviewService::NONE:
            if (!chosen) snprintf(text, sizeof(text), "Choose a job to see its preview.");
            break;
        case PreviewService::READY:
            if (!r.hasJob) snprintf(text, sizeof(text), "No XY moves to draw.");
            else if (!canvasOk) snprintf(text, sizeof(text), "Not enough memory to draw the preview.");
            break;
        case PreviewService::NO_CARD:
            snprintf(text, sizeof(text), "Insert a display SD card to preview this job.");
            break;
        case PreviewService::WAITING_FOR_JOB:
            snprintf(text, sizeof(text), "Downloaded for the preview when the job ends.");
            break;
        case PreviewService::FAILED:
            snprintf(text, sizeof(text), "No preview: %s", PreviewService::message());
            problem = retry = true;
            break;
        case PreviewService::CANCELLED:
            snprintf(text, sizeof(text), "Preview cancelled.");
            retry = true;
            break;
        default:
            break;
    }
    setText(previewInfo, text);
    lv_obj_set_style_text_color(previewInfo, problem ? UITheme::STATE_ALARM : UITheme::TEXT_MEDIUM, 0);
    show(previewInfo, !running && !uploading && text[0]);
    if (running) retry = false;
    show(retryButton, retry && !uploading);

    // The info line beside Use, with the last transform's summary and the preview's warnings
    // under it (13 §1, D108)
    char info[160] = "", warn[400] = "";
    // With Outline on, its summary takes the transform's place (14 §1)
    const char *tline = !chosen ? "" : OutlineService::on() ? OutlineService::summary() : TransformService::line();
    snprintf(warn, sizeof(warn), "%s", tline);
    if (s == PreviewService::READY) {
        formatInfo(info, sizeof(info), r);
        char own[200];
        formatWarnings(own, sizeof(own), r);
        if (own[0]) {
            size_t n = strlen(warn);
            snprintf(warn + n, sizeof(warn) - n, "%s%s", n ? ";  " : "", own);
        }
    }
    setText(infoLine, info);
    setText(warnLine, warn);
    setTextColor(warnLine, chosen && !OutlineService::on() && TransformService::lineIsError() ? UITheme::STATE_ALARM
                           : tline[0]                                 ? UITheme::TEXT_MEDIUM
                                                                      : UITheme::UI_WARNING);
}

// --- Building -----------------------------------------------------------------------------

void createFileLine(lv_obj_t *parent) {
    fileLine = button(parent, 8, 8, 784, 64, "", FONT_BIG, onFileLineClicked);
    lv_obj_t *icon = lv_obj_get_child(fileLine, 0);
    lv_label_set_text(icon, LV_SYMBOL_FILE);
    lv_obj_align(icon, LV_ALIGN_LEFT_MID, 14, 0);
    fileName = lv_label_create(fileLine);
    lv_obj_set_style_text_font(fileName, FONT_BIG, 0);
    lv_obj_set_width(fileName, 560);
    lv_label_set_long_mode(fileName, LV_LABEL_LONG_DOT);
    lv_obj_set_pos(fileName, 44, 6);
    fileDetail = lv_label_create(fileLine);
    lv_obj_set_style_text_font(fileDetail, FONT_SMALL, 0);
    lv_obj_set_style_text_color(fileDetail, UITheme::TEXT_MEDIUM, 0);
    lv_obj_set_size(fileDetail, 600, 20);  // one line, cut with "..."
    lv_label_set_long_mode(fileDetail, LV_LABEL_LONG_DOT);
    lv_obj_set_pos(fileDetail, 44, 34);
    lv_obj_t *change = lv_label_create(fileLine);
    lv_label_set_text(change, LV_SYMBOL_DIRECTORY "  Change");
    lv_obj_set_style_text_font(change, FONT_MID, 0);
    lv_obj_align(change, LV_ALIGN_RIGHT_MID, -16, 0);
}

void createBody(lv_obj_t *parent) {
    // The preview area: a frame, the canvas over it when there is a picture
    previewFrame = lv_obj_create(parent);
    lv_obj_set_pos(previewFrame, AREA_X - 1, AREA_Y - 1);
    lv_obj_set_size(previewFrame, AREA_W + 2, AREA_H + 2);
    lv_obj_set_style_bg_color(previewFrame, lv_color_hex(0x101010), 0);
    lv_obj_set_style_bg_opa(previewFrame, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(previewFrame, 1, 0);
    lv_obj_set_style_border_color(previewFrame, UITheme::BG_BUTTON, 0);
    lv_obj_set_style_radius(previewFrame, 0, 0);
    lv_obj_set_style_pad_all(previewFrame, 0, 0);
    lv_obj_clear_flag(previewFrame, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(previewFrame, LV_OBJ_FLAG_CLICKABLE);
    canvasOk = previewCanvas.create(parent, AREA_X, AREA_Y, AREA_W, AREA_H);
    if (canvasOk) lv_obj_add_flag(previewCanvas.object(), LV_OBJ_FLAG_HIDDEN);
    fitButton = button(parent, AREA_X + AREA_W - 76, AREA_Y + 4, 72, 40, "Fit", FONT_MID, onFitClicked);
    lv_obj_set_style_bg_opa(fitButton, LV_OPA_80, 0);
    lv_obj_add_flag(fitButton, LV_OBJ_FLAG_HIDDEN);

    previewInfo = label(parent, AREA_X + 16, AREA_Y + 64, FONT_MID, UITheme::TEXT_MEDIUM, "");
    lv_obj_set_width(previewInfo, AREA_W - 32);
    lv_obj_set_style_text_align(previewInfo, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(previewInfo, LV_LABEL_LONG_WRAP);

    // The info line and warnings, left of Use this job
    infoLine = label(parent, 8, 300, FONT_MID, UITheme::TEXT_LIGHT, "");
    warnLine = label(parent, 8, 328, FONT_SMALL, UITheme::UI_WARNING, "");
    bodyError = label(parent, 8, 328, FONT_SMALL, UITheme::STATE_ALARM, "");
    // One line each, cut with "..." (a label cuts only at a fixed height)
    for (lv_obj_t *l : {infoLine, warnLine, bodyError}) {
        lv_obj_set_size(l, 492, l == infoLine ? 24 : l == warnLine ? 20 : LV_SIZE_CONTENT);  // an error may wrap
        lv_label_set_long_mode(l, LV_LABEL_LONG_DOT);
    }

    // The upload, in the preview area while it runs
    uploadGroup = lv_obj_create(parent);
    lv_obj_set_pos(uploadGroup, AREA_X, AREA_Y + 30);
    lv_obj_set_size(uploadGroup, AREA_W, 150);
    lv_obj_set_style_bg_opa(uploadGroup, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(uploadGroup, 0, 0);
    lv_obj_set_style_pad_all(uploadGroup, 0, 0);
    lv_obj_clear_flag(uploadGroup, LV_OBJ_FLAG_SCROLLABLE);
    uploadText = label(uploadGroup, 0, 0, FONT_MID, UITheme::TEXT_LIGHT, "");
    lv_obj_set_width(uploadText, AREA_W);
    lv_obj_set_style_text_align(uploadText, LV_TEXT_ALIGN_CENTER, 0);
    uploadBar = lv_bar_create(uploadGroup);
    lv_obj_set_size(uploadBar, AREA_W - 120, 20);
    lv_obj_set_pos(uploadBar, 60, 40);
    lv_bar_set_range(uploadBar, 0, 1000);
    lv_obj_set_style_bg_color(uploadBar, UITheme::BG_BUTTON, 0);
    lv_obj_set_style_bg_color(uploadBar, UITheme::ACCENT_PRIMARY, LV_PART_INDICATOR);
    button(uploadGroup, (AREA_W - 160) / 2, 84, 160, 56, "Cancel", FONT_MID, onCancelUpload);
    lv_obj_add_flag(uploadGroup, LV_OBJ_FLAG_HIDDEN);

    retryButton = button(parent, AREA_X + (AREA_W - 160) / 2, AREA_Y + 120, 160, 48, LV_SYMBOL_REFRESH "  Retry", FONT_MID,
                         onRetryPreview);
    lv_obj_add_flag(retryButton, LV_OBJ_FLAG_HIDDEN);

    // The download and analysis, in the preview area while they run
    previewGroup = lv_obj_create(parent);
    lv_obj_set_pos(previewGroup, AREA_X, AREA_Y + 40);
    lv_obj_set_size(previewGroup, AREA_W, 116);
    lv_obj_set_style_bg_opa(previewGroup, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(previewGroup, 0, 0);
    lv_obj_set_style_pad_all(previewGroup, 0, 0);
    lv_obj_clear_flag(previewGroup, LV_OBJ_FLAG_SCROLLABLE);
    previewText = label(previewGroup, 0, 0, FONT_MID, UITheme::TEXT_LIGHT, "");
    lv_obj_set_width(previewText, AREA_W);
    lv_obj_set_style_text_align(previewText, LV_TEXT_ALIGN_CENTER, 0);
    previewBar = lv_bar_create(previewGroup);
    lv_obj_set_size(previewBar, AREA_W - 120, 16);
    lv_obj_set_pos(previewBar, 60, 32);
    lv_bar_set_range(previewBar, 0, 1000);
    lv_obj_set_style_bg_color(previewBar, UITheme::BG_BUTTON, 0);
    lv_obj_set_style_bg_color(previewBar, UITheme::ACCENT_PRIMARY, LV_PART_INDICATOR);
    button(previewGroup, (AREA_W - 160) / 2, 60, 160, 48, "Cancel", FONT_MID, onCancelPreview);
    lv_obj_add_flag(previewGroup, LV_OBJ_FLAG_HIDDEN);

    useButton = button(parent, 512, 296, 280, 56, "Use this job  " LV_SYMBOL_RIGHT, FONT_BIG, onUseClicked);
    setButtonColor(useButton, UITheme::BTN_PLAY);

    // The transforms' strip (13 §1); the sixth place is Outline's (M7)
    const int x0 = STRIP_X, x1 = STRIP_X + STRIP_W + STRIP_GAP;
    rotLButton = button(parent, x0, AREA_Y, STRIP_W, STRIP_H, "Rot L", FONT_SMALL, onTransformClicked,
                        (void *)(intptr_t)TransformService::ROTATE_CCW);
    rotRButton = button(parent, x1, AREA_Y, STRIP_W, STRIP_H, "Rot R", FONT_SMALL, onTransformClicked,
                        (void *)(intptr_t)TransformService::ROTATE_CW);
    flipHButton = button(parent, x0, AREA_Y + STRIP_ROW, STRIP_W, STRIP_H, "Flip H", FONT_SMALL, onTransformClicked,
                         (void *)(intptr_t)TransformService::FLIP_H);
    flipVButton = button(parent, x1, AREA_Y + STRIP_ROW, STRIP_W, STRIP_H, "Flip V", FONT_SMALL, onTransformClicked,
                         (void *)(intptr_t)TransformService::FLIP_V);
    undoButton = button(parent, x0, AREA_Y + 2 * STRIP_ROW, STRIP_W, STRIP_H, "Undo", FONT_SMALL, onUndoClicked);
    outlineButton = button(parent, x1, AREA_Y + 2 * STRIP_ROW, STRIP_W, STRIP_H, "Outline", FONT_SMALL, onOutlineClicked);
}

void createPicker(lv_obj_t *parent) {
    picker = lv_obj_create(parent);
    lv_obj_set_pos(picker, 0, 0);
    lv_obj_set_size(picker, 800, Frame::CONTENT_HEIGHT);
    lv_obj_set_style_bg_color(picker, UITheme::BG_DARKER, 0);
    lv_obj_set_style_bg_opa(picker, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(picker, 0, 0);
    lv_obj_set_style_radius(picker, 0, 0);
    lv_obj_set_style_pad_all(picker, 0, 0);
    lv_obj_clear_flag(picker, LV_OBJ_FLAG_SCROLLABLE);

    cardButtons[0] = button(picker, 8, 8, 148, 48, "Controller SD", FONT_MID, onCardClicked,
                            (void *)(intptr_t)FileService::CARD_CONTROLLER);
    cardButtons[1] = button(picker, 164, 8, 124, 48, "Display SD", FONT_MID, onCardClicked,
                            (void *)(intptr_t)FileService::CARD_DISPLAY);
    cardButtons[ONEDRIVE_CARD] = button(picker, 296, 8, 116, 48, "OneDrive", FONT_MID, onCardClicked,
                                        (void *)(intptr_t)ONEDRIVE_CARD);
    cardButtons[NEW_JOB_CARD] = button(picker, 420, 8, 104, 48, "New job", FONT_MID, onCardClicked,
                                       (void *)(intptr_t)NEW_JOB_CARD);
    pathLabel = label(picker, 534, 20, FONT_MID, UITheme::TEXT_LIGHT, "");
    lv_obj_set_width(pathLabel, 128);
    lv_label_set_long_mode(pathLabel, LV_LABEL_LONG_DOT);
    upButton = button(picker, 668, 8, 56, 48, LV_SYMBOL_UP, FONT_MID, onUpClicked);
    button(picker, 732, 8, 60, 48, LV_SYMBOL_CLOSE, FONT_MID, onCloseClicked);

    listBox = lv_obj_create(picker);
    lv_obj_set_pos(listBox, 8, 64);
    lv_obj_set_size(listBox, 784, Frame::CONTENT_HEIGHT - 72);
    lv_obj_set_style_bg_opa(listBox, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(listBox, 0, 0);
    lv_obj_set_style_pad_all(listBox, 0, 0);
    lv_obj_set_style_pad_row(listBox, 4, 0);
    lv_obj_set_flex_flow(listBox, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scroll_dir(listBox, LV_DIR_VER);

    lv_obj_add_flag(picker, LV_OBJ_FLAG_HIDDEN);
}

void createDialogs(lv_obj_t *parent) {
    deleteDialog = dialog(parent, 480, 196);
    deleteText = label(deleteDialog, 16, 16, FONT_MID, UITheme::TEXT_LIGHT, "");
    lv_obj_set_width(deleteText, 448);
    lv_label_set_long_mode(deleteText, LV_LABEL_LONG_WRAP);
    lv_obj_t *del = button(deleteDialog, 16, 124, 216, 56, LV_SYMBOL_TRASH "  Delete", FONT_BIG, onDeleteConfirmed);
    setButtonColor(del, COLOR_DELETE);
    button(deleteDialog, 248, 124, 216, 56, "Cancel", FONT_BIG, onDeleteCancelled);

    replaceDialog = dialog(parent, 520, 216);
    replaceText = label(replaceDialog, 16, 16, FONT_MID, UITheme::TEXT_LIGHT, "");
    lv_obj_set_width(replaceText, 488);
    lv_label_set_long_mode(replaceText, LV_LABEL_LONG_WRAP);
    button(replaceDialog, 16, 144, 236, 56, "Replace", FONT_BIG, onReplace);
    button(replaceDialog, 268, 144, 236, 56, "Cancel", FONT_BIG, onKeep);

    // The transform's report (13 §3): over the content, a list that scrolls
    reportDialog = dialog(parent, 784, 344);
    reportTitle = label(reportDialog, 16, 10, FONT_BIG, UITheme::TEXT_LIGHT, "");
    reportText = label(reportDialog, 16, 40, FONT_SMALL, UITheme::TEXT_MEDIUM, "");
    lv_obj_set_width(reportText, 752);
    lv_label_set_long_mode(reportText, LV_LABEL_LONG_WRAP);
    reportTable = lv_table_create(reportDialog);
    lv_obj_set_pos(reportTable, 8, 80);
    lv_obj_set_size(reportTable, 768, 186);
    lv_table_set_column_count(reportTable, 3);
    lv_table_set_column_width(reportTable, 0, 72);
    lv_table_set_column_width(reportTable, 1, 260);
    lv_table_set_column_width(reportTable, 2, 420);
    lv_obj_set_style_text_font(reportTable, FONT_SMALL, LV_PART_ITEMS);
    lv_obj_set_style_text_color(reportTable, UITheme::TEXT_LIGHT, LV_PART_ITEMS);
    lv_obj_set_style_bg_color(reportTable, UITheme::BG_DARKER, LV_PART_MAIN);
    lv_obj_set_style_bg_color(reportTable, UITheme::BG_DARKER, LV_PART_ITEMS);
    lv_obj_set_style_border_color(reportTable, UITheme::BG_BUTTON, LV_PART_ITEMS);
    lv_obj_set_style_pad_top(reportTable, 4, LV_PART_ITEMS);
    lv_obj_set_style_pad_bottom(reportTable, 4, LV_PART_ITEMS);
    lv_obj_set_style_pad_left(reportTable, 6, LV_PART_ITEMS);
    lv_obj_set_style_pad_right(reportTable, 6, LV_PART_ITEMS);
    lv_obj_clear_flag(reportTable, LV_OBJ_FLAG_CLICK_FOCUSABLE);
    reportClose = button(reportDialog, 588, 276, 180, 56, "Close", FONT_BIG, onReportClose);
    reportCancel = button(reportDialog, 396, 276, 180, 56, "Cancel", FONT_BIG, onReportClose);
    reportGo = button(reportDialog, 588, 276, 180, 56, "Continue", FONT_BIG, onReportGo);
    setButtonColor(reportGo, UITheme::BTN_PLAY);
}

}  // namespace

void JobScreen::create(lv_obj_t *parent) {
    createFileLine(parent);
    createBody(parent);
    createPicker(parent);
    NewJobForm::create(parent);
    createDialogs(parent);
}

void JobScreen::update() {
    const JobService::Choice &c = JobService::choice();
    char text[FileService::PATH_LEN + 64];
    char folder[FileService::PATH_LEN];
    char size[16];

    // The file line; a OneDrive file on its way first (05 §7)
    if (OneDriveService::downloading()) {
        setText(fileName, OneDriveService::downloadName());
        snprintf(text, sizeof(text), "Downloading from OneDrive: %d%%", (int)(OneDriveService::downloadProgress() * 100));
        setText(fileDetail, text);
    } else if (c.set) {
        shownFolder(folder, sizeof(folder), c.card, c.path, true);
        formatSize(size, sizeof(size), c.size);
        setText(fileName, c.name);
        // A new job: its generator instead of the working folder (10 §5)
        if (c.source[0]) {
            snprintf(text, sizeof(text), "%s     %s", size, c.source);
        } else {
            snprintf(text, sizeof(text), "%s     %s  %s", size, cardName(c.card), folder);
        }
        if (TransformService::steps()) {
            char net[FileService::NAME_LEN];
            TransformService::netName(net, sizeof(net));
            size_t n = strlen(text);
            snprintf(text + n, sizeof(text) - n, "     %s: uploads as %s", TransformService::netWord(), net);
        }
        setText(fileDetail, text);
    } else {
        setText(fileName, "No job chosen");
        setText(fileDetail, "Tap to choose a file.");
    }

    const char *driveNotice = OneDriveService::takeNotice();
    if (driveNotice) Frame::notice(driveNotice);

    // A new job made and chosen: the form and the picker close onto its preview (D114)
    if (NewJobForm::update()) lv_obj_add_flag(picker, LV_OBJ_FLAG_HIDDEN);

    // Run outline: its file written and uploaded, then Run (14 §2)
    if (OutlineService::takeReady()) {
        Frame::show(Frame::SCREEN_RUN);
        return;
    }
    OutlineService::State outlineState = OutlineService::state();
    bool outlineBusy = outlineState == OutlineService::WRITING || outlineState == OutlineService::UPLOADING;

    // Use this job, and the upload it may start
    JobService::Prep prep = JobService::prep();
    bool uploading = prep == JobService::PREP_UPLOADING || outlineBusy;
    if (outlineBusy) {
        setText(uploadText, outlineState == OutlineService::WRITING ? "Writing the outline check..."
                                                                     : "Uploading the outline check to the controller...");
        lv_bar_set_value(uploadBar, (int32_t)(OutlineService::progress() * 1000), LV_ANIM_OFF);
        lv_obj_clear_flag(uploadGroup, LV_OBJ_FLAG_HIDDEN);
    } else if (uploading) {
        uint32_t total = FileService::uploadTotal();
        uint32_t sent = FileService::uploadSent();
        const char *what = FileService::uploadState() == FileService::UPLOAD_CHECKING    ? "Checking the controller..."
                           : FileService::uploadState() == FileService::UPLOAD_VERIFYING ? "Checking the upload..."
                                                                                         : "Uploading to the controller...";
        setText(uploadText, what);
        lv_bar_set_value(uploadBar, total ? (int32_t)((uint64_t)sent * 1000 / total) : 0, LV_ANIM_OFF);
        lv_obj_clear_flag(uploadGroup, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(uploadGroup, LV_OBJ_FLAG_HIDDEN);
    }
    updatePreview(c.set, uploading);

    bool confirming = prep == JobService::PREP_CONFIRM_REPLACE;
    if (confirming && lv_obj_has_flag(lv_obj_get_parent(replaceDialog), LV_OBJ_FLAG_HIDDEN)) {
        snprintf(text, sizeof(text), "%s is already on the controller, in %s. Replace it?", c.name,
                 FileService::UPLOAD_FOLDER + 3);
        setText(replaceText, text);
        showDialog(replaceDialog, true);
    } else if (!confirming) {
        showDialog(replaceDialog, false);
    }

    bool outlineFailed = outlineState == OutlineService::FAILED;
    bool prepFailed = prep == JobService::PREP_FAILED || outlineFailed;
    setText(bodyError, outlineFailed ? OutlineService::error() : prepFailed ? JobService::prepError() : "");
    show(warnLine, !prepFailed);

    if (prep == JobService::PREP_READY) {
        JobService::prepTaken();
        Frame::show(Frame::SCREEN_RUN);
        return;
    }

    bool idle = TransformService::state() == TransformService::IDLE;
    bool canUse = c.set && MachineService::online() && !MachineService::jobActive() && !uploading && !confirming && idle;
    // With Outline on, Use this job is Run outline (14 §1)
    static bool useIsOutline = false;
    if (OutlineService::on() != useIsOutline) {
        useIsOutline = OutlineService::on();
        lv_label_set_text(lv_obj_get_child(useButton, 0),
                          useIsOutline ? "Run outline  " LV_SYMBOL_RIGHT : "Use this job  " LV_SYMBOL_RIGHT);
    }
    setEnabled(useButton, canUse && (!useIsOutline || !OutlineService::runReason()));
    setEnabled(fileLine, !uploading && !confirming);
    updateTransforms();

    updatePicker();
}
