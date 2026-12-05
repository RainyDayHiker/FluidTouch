#include "app/screens/new_job_form.h"
#include "app/entry.h"
#include "app/fonts.h"
#include "app/frame.h"
#include "app/widgets.h"
#include "services/generators.h"
#include "services/new_job_service.h"
#include "ui/ui_theme.h"
#include <stdio.h>
#include <string.h>

// The form (specs/10-new-jobs.md §4, D114). Content area 800 x 360:
//
//   y   0..48   the title and Close
//   y  48..294  scrolls: the bit line, the set-up text, the main fields (three to a row, a
//               switch in a field's place before the fields it turns off), the fold and the
//               advanced fields under it
//   y 296..360  the summary, Defaults, Create
//
// Fields are 40 px tall (D114: smaller than Settings' 48, to see how it feels).

using namespace Widgets;

namespace {

const lv_font_t *const FONT_LARGE = &lrt_font_24;
const lv_font_t *const FONT_BIG = &lrt_font_20;
const lv_font_t *const FONT_MID = &lrt_font_18;
const lv_font_t *const FONT_SMALL = &lrt_font_14;

const int CELL_W = 256, CELL_H = 62, LABEL_W = 92, BOX_X = 94, BOX_W = 92, BOX_H = 40, UNIT_X = 192;
const int SCROLL_Y = 48, SCROLL_H = 246, FOOT_Y = 296;

lv_obj_t *panel;
lv_obj_t *titleLabel;
lv_obj_t *scroll;
lv_obj_t *bitLabel;
lv_obj_t *setupLabel;
lv_obj_t *mainGrid;
lv_obj_t *foldButton;
lv_obj_t *foldLabel;
lv_obj_t *advGrid;
lv_obj_t *summaryLabel;
lv_obj_t *defaultsButton;
lv_obj_t *createButton;

int gen = 0;
bool foldOpen = false;

struct FieldWidgets {
    lv_obj_t *box;
    lv_obj_t *value;
    lv_obj_t *message;
};
FieldWidgets fields[Generators::MAX_FIELDS];
lv_obj_t *switchBoxes[Generators::MAX_SWITCHES];

// Each field's message as last checked, and whether any is shown
const char *messages[Generators::MAX_FIELDS];
uint32_t shownMessages = 0;
char planSummary[160] = "";

lv_obj_t *grid(lv_obj_t *parent) {
    lv_obj_t *g = lv_obj_create(parent);
    lv_obj_set_size(g, 784, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(g, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(g, 0, 0);
    lv_obj_set_style_pad_all(g, 0, 0);
    lv_obj_set_style_pad_column(g, 8, 0);
    lv_obj_set_style_pad_row(g, 2, 0);
    lv_obj_set_flex_flow(g, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_clear_flag(g, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(g, LV_OBJ_FLAG_CLICKABLE);
    return g;
}

lv_obj_t *cell(lv_obj_t *parent) {
    lv_obj_t *c = lv_obj_create(parent);
    lv_obj_set_size(c, CELL_W, CELL_H);
    lv_obj_set_style_bg_opa(c, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(c, 0, 0);
    lv_obj_set_style_pad_all(c, 0, 0);
    lv_obj_clear_flag(c, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(c, LV_OBJ_FLAG_CLICKABLE);
    return c;
}

bool switchOffFor(int field) {
    const Generators::Generator &g = Generators::at(gen);
    const bool *sw = NewJobService::switches(gen);
    for (int i = 0; i < g.switchCount(); i++) {
        if (!sw[i] && (g.switchInfo(i).turnsOff & (1u << field))) return true;
    }
    return false;
}

// Every field's message, the set-up text, the fold's title and the summary, again (§4: on any
// change of a field or a switch)
void refresh() {
    const Generators::Generator &g = Generators::at(gen);
    const Generators::Text *texts = NewJobService::texts(gen);
    const bool *sw = NewJobService::switches(gen);
    memset(messages, 0, sizeof(messages));
    shownMessages = g.messages(texts, sw, messages);
    char text[400];
    g.setupText(sw, text, sizeof(text));
    setText(setupLabel, text);

    int foldMessages = 0;
    for (int i = 0; i < g.fieldCount(); i++) {
        FieldWidgets &f = fields[i];
        bool off = switchOffFor(i);
        const char *m = off ? nullptr : messages[i];
        setText(f.value, texts[i]);
        setText(f.message, m ? m : "");
        lv_obj_set_style_border_color(f.box, m ? UITheme::STATE_ALARM : UITheme::BORDER_LIGHT, 0);
        setEnabled(f.box, !off);
        if (m && g.field(i).advanced) foldMessages++;
    }
    for (int i = 0; i < g.switchCount(); i++) {
        if (sw[i]) {
            lv_obj_add_state(switchBoxes[i], LV_STATE_CHECKED);
        } else {
            lv_obj_clear_state(switchBoxes[i], LV_STATE_CHECKED);
        }
    }

    // A closed fold with a message: its title in red with the count (§4)
    bool red = !foldOpen && foldMessages;
    if (red) {
        snprintf(text, sizeof(text), LV_SYMBOL_RIGHT "  %s \xC2\xB7 %d value%s marked in red", g.advancedTitle(), foldMessages,
                 foldMessages == 1 ? "" : "s");
    } else {
        snprintf(text, sizeof(text), "%s  %s", foldOpen ? LV_SYMBOL_DOWN : LV_SYMBOL_RIGHT, g.advancedTitle());
    }
    setText(foldLabel, text);
    setTextColor(foldLabel, red ? UITheme::STATE_ALARM : UITheme::TEXT_LIGHT);
    if (foldOpen) {
        lv_obj_clear_flag(advGrid, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(advGrid, LV_OBJ_FLAG_HIDDEN);
    }

    char name[64];
    if (shownMessages || !g.plan(texts, sw, planSummary, sizeof(planSummary), name, sizeof(name))) planSummary[0] = '\0';
}

// The summary line and Create, from the last check and the service's state
void showSummary() {
    NewJobService::State st = NewJobService::state();
    const char *reason = NewJobService::reason();
    const char *text = planSummary;
    lv_color_t color = UITheme::TEXT_LIGHT;
    if (st == NewJobService::WRITING) {
        text = "Writing the job to the display SD...";
    } else if (st == NewJobService::FAILED) {
        text = NewJobService::error();
        color = UITheme::STATE_ALARM;
    } else if (shownMessages) {
        text = "Fix the values marked in red.";
        color = UITheme::STATE_ALARM;
    } else if (reason) {
        text = reason;
        color = UITheme::UI_WARNING;
    }
    setText(summaryLabel, text);
    setTextColor(summaryLabel, color);
    setEnabled(createButton, !shownMessages && !reason);
    setEnabled(defaultsButton, st != NewJobService::WRITING);
}

void onFieldDone(const char *text, void *ctx) {
    NewJobService::setText(gen, (int)(intptr_t)ctx, text);
    refresh();
    showSummary();
}

void onFieldClicked(lv_event_t *e) {
    int i = (int)(intptr_t)lv_event_get_user_data(e);
    const Generators::Generator &g = Generators::at(gen);
    Generators::Field f = g.field(i);
    char title[96];
    snprintf(title, sizeof(title), "%s (%s)", f.label, f.unit);
    Entry::decimal(title, NewJobService::texts(gen)[i], g.limitsText(i), onFieldDone, (void *)(intptr_t)i);
}

// The switch's whole cell is the tap target (the box and its two-line label)
void onSwitchClicked(lv_event_t *e) {
    int i = (int)(intptr_t)lv_event_get_user_data(e);
    NewJobService::setSwitch(gen, i, !NewJobService::switches(gen)[i]);
    refresh();
    showSummary();
}

void onFoldClicked(lv_event_t *) {
    foldOpen = !foldOpen;
    refresh();
    if (foldOpen) {
        lv_obj_update_layout(scroll);
        lv_obj_scroll_to_view(advGrid, LV_ANIM_ON);
    }
}

void onDefaults(lv_event_t *) {
    NewJobService::defaults(gen);
    refresh();
    showSummary();
}

void onCreate(lv_event_t *) {
    if (!NewJobService::create(gen)) {
        const char *why = NewJobService::reason();
        Frame::notice(why ? why : "Fix the values marked in red.");
    }
    showSummary();
}

void onClose(lv_event_t *) { lv_obj_add_flag(panel, LV_OBJ_FLAG_HIDDEN); }

void addField(lv_obj_t *parent, int i) {
    Generators::Field f = Generators::at(gen).field(i);
    lv_obj_t *c = cell(parent);
    lv_obj_t *name = label(c, 0, 10, FONT_MID, UITheme::TEXT_LIGHT, f.label);
    lv_obj_set_width(name, LABEL_W);
    lv_label_set_long_mode(name, LV_LABEL_LONG_DOT);

    FieldWidgets &w = fields[i];
    w.box = button(c, BOX_X, 0, BOX_W, BOX_H, "", FONT_MID, onFieldClicked, (void *)(intptr_t)i);
    lv_obj_set_style_bg_color(w.box, UITheme::BG_DARK, 0);
    lv_obj_set_style_border_width(w.box, 1, 0);
    w.value = lv_obj_get_child(w.box, 0);
    lv_obj_set_width(w.value, BOX_W - 16);
    lv_label_set_long_mode(w.value, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_align(w.value, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_align(w.value, LV_ALIGN_RIGHT_MID, -8, 0);

    lv_obj_t *unit = label(c, UNIT_X, 12, FONT_SMALL, UITheme::TEXT_MEDIUM, f.unit);
    lv_obj_set_size(unit, CELL_W - UNIT_X, 18);  // one line
    lv_label_set_long_mode(unit, LV_LABEL_LONG_DOT);

    w.message = label(c, 0, BOX_H + 2, FONT_SMALL, UITheme::STATE_ALARM, "");
    lv_obj_set_size(w.message, CELL_W, 18);
    lv_label_set_long_mode(w.message, LV_LABEL_LONG_DOT);
}

void addSwitch(lv_obj_t *parent, int i) {
    lv_obj_t *c = cell(parent);
    lv_obj_add_flag(c, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(c, onSwitchClicked, LV_EVENT_CLICKED, (void *)(intptr_t)i);
    // A checkbox's own text doesn't wrap: the box alone, the label beside it
    lv_obj_t *box = lv_checkbox_create(c);
    lv_checkbox_set_text(box, "");
    lv_obj_set_pos(box, 0, 8);
    lv_obj_clear_flag(box, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(box, UITheme::BG_DARK, LV_PART_INDICATOR);
    lv_obj_set_style_border_color(box, UITheme::BORDER_LIGHT, LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(box, UITheme::ACCENT_PRIMARY, LV_PART_INDICATOR | LV_STATE_CHECKED);
    lv_obj_set_style_border_color(box, UITheme::ACCENT_PRIMARY, LV_PART_INDICATOR | LV_STATE_CHECKED);
    lv_obj_t *text = label(c, 34, 0, FONT_MID, UITheme::TEXT_LIGHT, Generators::at(gen).switchInfo(i).label);
    lv_obj_set_width(text, CELL_W - 34);
    lv_label_set_long_mode(text, LV_LABEL_LONG_WRAP);
    switchBoxes[i] = box;
}

// The fields in the library's order, each switch in a field's place before the first field it
// turns off (Surfacing's before Probe X)
void build() {
    const Generators::Generator &g = Generators::at(gen);
    lv_obj_clean(mainGrid);
    lv_obj_clean(advGrid);
    memset(fields, 0, sizeof(fields));
    memset(switchBoxes, 0, sizeof(switchBoxes));
    bool placed[Generators::MAX_SWITCHES] = {};
    for (int i = 0; i < g.fieldCount() && i < Generators::MAX_FIELDS; i++) {
        bool advanced = g.field(i).advanced;
        for (int s = 0; s < g.switchCount() && s < Generators::MAX_SWITCHES; s++) {
            uint32_t off = g.switchInfo(s).turnsOff;
            if (!placed[s] && off && (off & ((1u << (i + 1)) - 1)) == (1u << i)) {
                addSwitch(advanced ? advGrid : mainGrid, s);
                placed[s] = true;
            }
        }
        addField(advanced ? advGrid : mainGrid, i);
    }
    // A switch that turns nothing off ends the main group
    for (int s = 0; s < g.switchCount() && s < Generators::MAX_SWITCHES; s++) {
        if (!placed[s]) addSwitch(mainGrid, s);
    }
}

}  // namespace

namespace NewJobForm {

void create(lv_obj_t *parent) {
    panel = lv_obj_create(parent);
    lv_obj_set_pos(panel, 0, 0);
    lv_obj_set_size(panel, 800, Frame::CONTENT_HEIGHT);
    lv_obj_set_style_bg_color(panel, UITheme::BG_DARKER, 0);
    lv_obj_set_style_bg_opa(panel, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(panel, 0, 0);
    lv_obj_set_style_radius(panel, 0, 0);
    lv_obj_set_style_pad_all(panel, 0, 0);
    lv_obj_clear_flag(panel, LV_OBJ_FLAG_SCROLLABLE);

    titleLabel = label(panel, 8, 10, FONT_LARGE, UITheme::TEXT_LIGHT, "");
    button(panel, 708, 4, 84, 40, LV_SYMBOL_CLOSE, FONT_MID, onClose);

    scroll = lv_obj_create(panel);
    lv_obj_set_pos(scroll, 0, SCROLL_Y);
    lv_obj_set_size(scroll, 800, SCROLL_H);
    lv_obj_set_style_bg_opa(scroll, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(scroll, 0, 0);
    lv_obj_set_style_radius(scroll, 0, 0);
    lv_obj_set_style_pad_hor(scroll, 8, 0);
    lv_obj_set_style_pad_ver(scroll, 0, 0);
    lv_obj_set_style_pad_row(scroll, 6, 0);
    lv_obj_set_flex_flow(scroll, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scroll_dir(scroll, LV_DIR_VER);

    bitLabel = lv_label_create(scroll);
    lv_obj_set_width(bitLabel, 784);
    lv_obj_set_style_text_font(bitLabel, FONT_MID, 0);
    lv_obj_set_style_text_color(bitLabel, UITheme::TEXT_MEDIUM, 0);
    lv_label_set_long_mode(bitLabel, LV_LABEL_LONG_WRAP);
    setupLabel = lv_label_create(scroll);
    lv_obj_set_width(setupLabel, 784);
    lv_obj_set_style_text_font(setupLabel, FONT_MID, 0);
    lv_obj_set_style_text_color(setupLabel, UITheme::TEXT_LIGHT, 0);
    lv_label_set_long_mode(setupLabel, LV_LABEL_LONG_WRAP);
    lv_obj_t *rule = lv_obj_create(scroll);
    lv_obj_set_size(rule, 784, 1);
    lv_obj_set_style_bg_color(rule, UITheme::BG_BUTTON, 0);
    lv_obj_set_style_border_width(rule, 0, 0);

    mainGrid = grid(scroll);
    foldButton = button(scroll, 0, 0, 784, 40, "", FONT_MID, onFoldClicked);
    lv_obj_set_style_bg_opa(foldButton, LV_OPA_TRANSP, 0);
    lv_obj_set_style_shadow_width(foldButton, 0, 0);
    foldLabel = lv_obj_get_child(foldButton, 0);
    lv_obj_align(foldLabel, LV_ALIGN_LEFT_MID, 0, 0);
    advGrid = grid(scroll);

    lv_obj_t *foot = lv_obj_create(panel);
    lv_obj_set_pos(foot, 8, FOOT_Y - 2);
    lv_obj_set_size(foot, 784, 1);
    lv_obj_set_style_bg_color(foot, UITheme::BG_BUTTON, 0);
    lv_obj_set_style_border_width(foot, 0, 0);
    summaryLabel = label(panel, 8, FOOT_Y + 6, FONT_SMALL, UITheme::TEXT_LIGHT, "");
    lv_obj_set_size(summaryLabel, 424, 52);
    lv_label_set_long_mode(summaryLabel, LV_LABEL_LONG_WRAP);
    defaultsButton = button(panel, 440, FOOT_Y + 6, 160, 48, "Defaults", FONT_BIG, onDefaults);
    createButton = button(panel, 612, FOOT_Y + 6, 180, 48, "Create  " LV_SYMBOL_RIGHT, FONT_BIG, onCreate);
    setButtonColor(createButton, UITheme::BTN_PLAY);

    lv_obj_add_flag(panel, LV_OBJ_FLAG_HIDDEN);
}

void open(int g) {
    gen = g;
    NewJobService::open(gen);
    const Generators::Generator &gr = Generators::at(gen);
    setText(titleLabel, gr.title());
    setText(bitLabel, gr.bitLine());
    foldOpen = false;  // closed when the form opens, as in the editor (D107)
    build();
    refresh();
    showSummary();
    lv_obj_scroll_to_y(scroll, 0, LV_ANIM_OFF);
    lv_obj_clear_flag(panel, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(panel);
}

bool isOpen() { return panel && !lv_obj_has_flag(panel, LV_OBJ_FLAG_HIDDEN); }

bool update() {
    bool done = NewJobService::takeDone();
    if (done) {
        lv_obj_add_flag(panel, LV_OBJ_FLAG_HIDDEN);
        return true;
    }
    if (isOpen()) showSummary();
    return false;
}

}  // namespace NewJobForm
