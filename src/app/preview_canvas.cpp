#include "app/preview_canvas.h"
#include "services/preview_service.h"
#include "services/segment_list.h"
#include <Arduino.h>
#include <esp_heap_caps.h>
#include <math.h>

// Drawing straight into the canvas buffer, as spike S2 chose over LVGL's draw functions
// (D28): lines by DDA after clipping, arcs as chords within a quarter pixel.

namespace {

// Colours (P4, D82): depth levels light to dark over the job's cut Z range, rapids grey
const uint32_t LEVELS[8] = {0xCDEBFF, 0x9BD7FF, 0x6CC0FF, 0x3FA6F5, 0x1E88E0, 0x1270C8, 0x0C5AA8, 0x084488};
const uint32_t RAPID = 0x5A5A5A;
const uint32_t BACKGROUND = 0x101010;
const uint32_t STOCK = 0xB08D57;
const uint32_t ZERO = 0xE8E8E8;
const uint32_t PROBE = 0xFB8C00;
const int MAX_ZOOM = 16;
const int MARGIN = 10;  // pixels around the job at Fit
const int DRAG_START = 16;      // pixels a finger moves before a press is a drag
const uint32_t DOUBLE_TAP_MS = 400;  // the second tap's release after the first's, at most
const int DOUBLE_TAP_PX = 40;   // the second tap's distance from the first, at most
// Run mode (D89): what is done in one bright colour over Job's picture
const uint32_t CUT = 0x5BE37D;
const uint32_t CUT_RAPID = 0x9A9A9A;
const uint32_t MARKER = 0xFF4A3D;
const int MARKER_SIZE = 21;     // pixels, odd so the cross has a middle
const float FOLLOW_EDGE = 0.15f;  // zoomed in, the view centres when the tool comes this close to an edge

// The Outline view (14 §1): the job's colours this far toward the background, the loops over it
const float DIM = 0.72f;
const uint32_t OUTLINE = 0xFFD54A;

uint16_t rgb(uint32_t hex) { return lv_color_to_u16(lv_color_hex(hex)); }

uint32_t dimmed(uint32_t hex) {
    auto mix = [](uint32_t c, uint32_t b) { return (uint32_t)(c + (b - (float)c) * DIM + 0.5f); };
    uint32_t r = mix((hex >> 16) & 0xFF, (BACKGROUND >> 16) & 0xFF);
    uint32_t g = mix((hex >> 8) & 0xFF, (BACKGROUND >> 8) & 0xFF);
    uint32_t b = mix(hex & 0xFF, BACKGROUND & 0xFF);
    return (r << 16) | (g << 8) | b;
}

}  // namespace

namespace PreviewDraw {

struct Target {
    uint16_t *pixels;
    int stride;  // pixels
    int w, h;
};

// The moves' colours: depth levels and rapids
struct Palette {
    uint16_t levels[8];
    uint16_t rapid;
};

}  // namespace PreviewDraw

using PreviewDraw::Palette;
using PreviewDraw::Target;

namespace {

// Job's colours: depth levels, rapids grey
Palette jobColours() {
    Palette p;
    for (int i = 0; i < 8; i++) p.levels[i] = rgb(LEVELS[i]);
    p.rapid = rgb(RAPID);
    return p;
}

// The Outline view: the job dimmed
Palette dimColours() {
    Palette p;
    for (int i = 0; i < 8; i++) p.levels[i] = rgb(dimmed(LEVELS[i]));
    p.rapid = rgb(dimmed(RAPID));
    return p;
}

// Run mode: what is done
Palette cutColours() {
    Palette p;
    for (int i = 0; i < 8; i++) p.levels[i] = rgb(CUT);
    p.rapid = rgb(CUT_RAPID);
    return p;
}

inline void plot(const Target &t, int x, int y, uint16_t c) {
    if (x >= 0 && x < t.w && y >= 0 && y < t.h) t.pixels[y * t.stride + x] = c;
}

inline void plot2(const Target &t, int x, int y, uint16_t c) {
    plot(t, x, y, c);
    plot(t, x + 1, y, c);
    plot(t, x, y + 1, c);
    plot(t, x + 1, y + 1, c);
}

// A line in pixel coordinates, clipped to the canvas (Liang-Barsky), 1 or 2 pixels wide; dashed
// when `dash` is set (on and off in pixels)
void line(const Target &t, float x0, float y0, float x1, float y1, uint16_t c, bool thick, int dash = 0) {
    float dx = x1 - x0, dy = y1 - y0;
    float t0 = 0, t1 = 1;
    const float p[4] = {-dx, dx, -dy, dy};
    const float q[4] = {x0 + 1, (t.w) - x0, y0 + 1, (t.h) - y0};
    for (int i = 0; i < 4; i++) {
        if (p[i] == 0) {
            if (q[i] < 0) return;
        } else {
            float r = q[i] / p[i];
            if (p[i] < 0) {
                if (r > t1) return;
                if (r > t0) t0 = r;
            } else {
                if (r < t0) return;
                if (r < t1) t1 = r;
            }
        }
    }
    float ax = x0 + t0 * dx, ay = y0 + t0 * dy;
    float bx = x0 + t1 * dx, by = y0 + t1 * dy;
    float adx = fabsf(bx - ax), ady = fabsf(by - ay);
    int steps = (int)(adx > ady ? adx : ady) + 1;
    float sx = (bx - ax) / steps, sy = (by - ay) / steps;
    for (int i = 0; i <= steps; i++) {
        if (!dash || (i / dash) % 2 == 0) {
            int x = (int)floorf(ax + 0.5f), y = (int)floorf(ay + 0.5f);
            if (thick) {
                plot2(t, x, y, c);
            } else {
                plot(t, x, y, c);
            }
        }
        ax += sx;
        ay += sy;
    }
}

}  // namespace

bool PreviewCanvas::create(lv_obj_t *parent, int x, int y, int w, int h, bool runMode) {
    width = w;
    height = h;
    run = runMode;
    size_t bytes = LV_CANVAS_BUF_SIZE(w, h, 16, LV_DRAW_BUF_STRIDE_ALIGN);
    buffer = heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!buffer) {
        Serial.printf("PreviewCanvas: no memory for %d x %d (%lu bytes)\n", w, h, (unsigned long)bytes);
        return false;
    }
    // A plain box the canvas's size: it clips the canvas while a drag moves it
    box = lv_obj_create(parent);
    lv_obj_remove_style_all(box);
    lv_obj_set_pos(box, x, y);
    lv_obj_set_size(box, w, h);
    lv_obj_set_style_bg_color(box, lv_color_hex(BACKGROUND), 0);
    lv_obj_set_style_bg_opa(box, LV_OPA_COVER, 0);
    lv_obj_clear_flag(box, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(box, LV_OBJ_FLAG_CLICKABLE);

    canvas = lv_canvas_create(box);
    lv_canvas_set_buffer(canvas, buffer, w, h, LV_COLOR_FORMAT_RGB565);
    lv_obj_set_pos(canvas, 0, 0);
    lv_obj_add_flag(canvas, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(canvas, LV_OBJ_FLAG_SCROLLABLE);
    // A drag moves the view, not whatever scrolls behind it
    lv_obj_clear_flag(canvas, LV_OBJ_FLAG_SCROLL_CHAIN);
    lv_obj_clear_flag(canvas, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_event_cb(canvas, onEvent, LV_EVENT_PRESSED, this);
    lv_obj_add_event_cb(canvas, onEvent, LV_EVENT_PRESSING, this);
    lv_obj_add_event_cb(canvas, onEvent, LV_EVENT_RELEASED, this);
    lv_obj_add_event_cb(canvas, onEvent, LV_EVENT_PRESS_LOST, this);
    lv_canvas_fill_bg(canvas, lv_color_hex(BACKGROUND), LV_OPA_COVER);

    if (run) {
        // The tool: a cross, its own object so moving it draws nothing on the canvas. A child
        // of the canvas, so a drag moves it with the picture
        marker = lv_obj_create(canvas);
        lv_obj_remove_style_all(marker);
        lv_obj_set_size(marker, MARKER_SIZE, MARKER_SIZE);
        lv_obj_clear_flag(marker, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_clear_flag(marker, LV_OBJ_FLAG_SCROLLABLE);
        for (int i = 0; i < 2; i++) {
            lv_obj_t *bar = lv_obj_create(marker);
            lv_obj_remove_style_all(bar);
            lv_obj_set_size(bar, i ? 5 : MARKER_SIZE, i ? MARKER_SIZE : 5);
            lv_obj_set_pos(bar, i ? MARKER_SIZE / 2 - 2 : 0, i ? 0 : MARKER_SIZE / 2 - 2);
            lv_obj_set_style_bg_color(bar, lv_color_hex(MARKER), 0);
            lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, 0);
            lv_obj_set_style_border_color(bar, lv_color_hex(0x000000), 0);
            lv_obj_set_style_border_width(bar, 1, 0);
            lv_obj_clear_flag(bar, LV_OBJ_FLAG_CLICKABLE);
        }
        lv_obj_add_flag(marker, LV_OBJ_FLAG_HIDDEN);
    }
    return true;
}

void PreviewCanvas::onEvent(lv_event_t *e) {
    PreviewCanvas *self = (PreviewCanvas *)lv_event_get_user_data(e);
    lv_event_code_t code = lv_event_get_code(e);
    lv_indev_t *indev = lv_indev_active();
    lv_point_t p = {0, 0};
    if (indev) lv_indev_get_point(indev, &p);

    if (code == LV_EVENT_PRESSED) {
        self->pressAt = p;
        self->dragging = false;
    } else if (code == LV_EVENT_PRESSING) {
        // Only zoomed in: at Fit the whole job is already shown
        int dx = p.x - self->pressAt.x, dy = p.y - self->pressAt.y;
        if (!self->dragging && self->zoomLevel > 1 && PreviewService::segments() &&
            (dx * dx + dy * dy) >= DRAG_START * DRAG_START) {
            self->dragging = true;
        }
        // The picture already drawn moves with the finger
        if (self->dragging) lv_obj_set_pos(self->canvas, dx, dy);
    } else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
        if (self->dragging) {
            lv_obj_set_pos(self->canvas, 0, 0);
            self->pan(p.x - self->pressAt.x, p.y - self->pressAt.y);
            self->dragging = false;
            self->follow = false;
            self->haveTap = false;
            self->draw();
            return;
        }
        if (code == LV_EVENT_PRESS_LOST) return;
        // A tap. Two within DOUBLE_TAP_MS and DOUBLE_TAP_PX of each other are a double tap (not
        // LVGL's DOUBLE_CLICKED: its 10 px limit misses many finger taps, and a quick third and
        // fourth tap count as triple and single, not as a second double tap)
        uint32_t now = lv_tick_get();
        int dx = self->pressAt.x - self->tapAt.x, dy = self->pressAt.y - self->tapAt.y;
        if (self->haveTap && lv_tick_diff(now, self->tapMs) <= DOUBLE_TAP_MS &&
            dx * dx + dy * dy <= DOUBLE_TAP_PX * DOUBLE_TAP_PX) {
            self->haveTap = false;
            lv_area_t a;
            lv_obj_get_coords(self->canvas, &a);
            self->zoomAt(self->pressAt.x - a.x1, self->pressAt.y - a.y1);
            self->follow = true;
            self->draw();
        } else {
            self->haveTap = true;
            self->tapAt = self->pressAt;
            self->tapMs = now;
        }
    }
}

void PreviewCanvas::pan(int dx, int dy) {
    // A drag right shows what was to the left: the view moves the other way
    view.ox -= dx / view.scale;
    view.oy += dy / view.scale;
    keepInView();
}

void PreviewCanvas::keepInView() {
    // At least KEEP pixels of what Fit shows stay on the canvas
    const float KEEP = 20;
    float hw = (width * 0.5f - KEEP) / view.scale, hh = (height * 0.5f - KEEP) / view.scale;
    float cx = view.ox + (width * 0.5f) / view.scale, cy = view.oy + (height * 0.5f) / view.scale;
    float kx = cx < fitMinX - hw ? fitMinX - hw : cx > fitMaxX + hw ? fitMaxX + hw : cx;
    float ky = cy < fitMinY - hh ? fitMinY - hh : cy > fitMaxY + hh ? fitMaxY + hh : cy;
    view.ox += kx - cx;
    view.oy += ky - cy;
}

void PreviewCanvas::computeFit() {
    const PreviewService::Summary &s = PreviewService::summary();
    double minX = s.jobMinX, maxX = s.jobMaxX, minY = s.jobMinY, maxY = s.jobMaxY;
    if (s.hasStock) {
        minX = fmin(minX, s.stockMinX);
        maxX = fmax(maxX, s.stockMaxX);
        minY = fmin(minY, s.stockMinY);
        maxY = fmax(maxY, s.stockMaxY);
    }
    double w = maxX - minX, h = maxY - minY;
    if (w < 1) w = 1;
    if (h < 1) h = 1;
    double sx = (width - 2 * MARGIN) / w, sy = (height - 2 * MARGIN) / h;
    fitScale = (float)(sx < sy ? sx : sy);
    fitMinX = (float)minX;
    fitMaxX = (float)maxX;
    fitMinY = (float)minY;
    fitMaxY = (float)maxY;
    view.scale = fitScale;
    view.ox = (float)((minX + maxX) * 0.5 - (width * 0.5) / fitScale);
    view.oy = (float)((minY + maxY) * 0.5 - (height * 0.5) / fitScale);
}

void PreviewCanvas::fit() {
    zoomLevel = 1;
    follow = true;
    if (PreviewService::summary().hasJob) computeFit();
}

void PreviewCanvas::zoomAt(int px, int py) {
    if (!PreviewService::segments()) return;
    float mx = view.ox + px / view.scale;
    float my = view.oy + (height - 1 - py) / view.scale;
    if (zoomLevel < MAX_ZOOM) zoomLevel *= 2;
    view.scale = fitScale * zoomLevel;
    view.ox = mx - (width * 0.5f) / view.scale;
    view.oy = my - (height * 0.5f) / view.scale;
    keepInView();
}

void PreviewCanvas::drawMoves(const Target &t, uint32_t from, uint32_t to, const Palette &pal) {
    const SegmentList *list = PreviewService::segments();
    if (!list || from >= to) return;
    const View v = view;
    auto px = [&](float x) { return (x - v.ox) * v.scale; };
    auto py = [&](float y) { return (height - 1) - (y - v.oy) * v.scale; };
    const float top = list->hasCut() ? list->cutTop() : 0;
    const float range = list->hasCut() ? list->cutTop() - list->cutBottom() : 0;
    auto level = [&](float z) {
        if (range < 0.01f) return pal.levels[4];
        int i = (int)((top - z) / range * 8);
        return pal.levels[i < 0 ? 0 : i > 7 ? 7 : i];
    };

    // File order: a later pass is drawn over an earlier one
    SegmentList::Reader reader(*list, from / SegmentList::CHECKPOINT_EVERY);
    SegmentList::Move m;
    while (reader.next(m)) {
        if (m.record < from) continue;
        if (m.record >= to) break;
        if (m.kind == SegmentList::RAPID || m.fixed) {
            line(t, px(m.x0), py(m.y0), px(m.x1), py(m.y1), pal.rapid, false);
            continue;
        }
        uint16_t c = level(m.z1);
        if (m.kind == SegmentList::FEED) {
            if (m.x0 == m.x1 && m.y0 == m.y1) {
                // A plunge as a dot; a retract isn't drawn
                if (m.z1 < m.z0) {
                    int x = (int)floorf(px(m.x1) + 0.5f), y = (int)floorf(py(m.y1) + 0.5f);
                    for (int dy = -1; dy <= 1; dy++) {
                        for (int dx = -1; dx <= 1; dx++) plot(t, x + dx, y + dy, c);
                    }
                }
                continue;
            }
            line(t, px(m.x0), py(m.y0), px(m.x1), py(m.y1), c, true);
            continue;
        }
        // An arc, as chords within a quarter pixel of it
        float rPx = m.r * v.scale;
        float pcx = px(m.cx), pcy = py(m.cy);
        if (pcx + rPx < -2 || pcx - rPx > width + 2 || pcy + rPx < -2 || pcy - rPx > height + 2) continue;
        int n = 1;
        if (rPx > 0.5f) {
            float step = 2.0f * acosf(1.0f - 0.25f / rPx);
            n = (int)ceilf(fabsf(m.sweep) / step);
            if (n < 1) n = 1;
            if (n > 720) n = 720;
        }
        float da = m.sweep / n;
        float cosd = cosf(da), sind = sinf(da);
        float vx = m.x0 - m.cx, vy = m.y0 - m.cy;
        float lastX = px(m.x0), lastY = py(m.y0);
        for (int i = 0; i < n; i++) {
            float nx = vx * cosd - vy * sind;
            float ny = vx * sind + vy * cosd;
            vx = nx;
            vy = ny;
            float x = i == n - 1 ? px(m.x1) : px(m.cx + vx);
            float y = i == n - 1 ? py(m.y1) : py(m.cy + vy);
            line(t, lastX, lastY, x, y, c, true);
            lastX = x;
            lastY = y;
        }
    }
}

void PreviewCanvas::drawOverlays(const Target &t) {
    const PreviewService::Summary &s = PreviewService::summary();
    const View v = view;
    auto px = [&](float x) { return (x - v.ox) * v.scale; };
    auto py = [&](float y) { return (height - 1) - (y - v.oy) * v.scale; };
    // The stock box dashed, job zero as a cross, the probe point as a ring
    if (s.hasStock) {
        const uint16_t sc = rgb(STOCK);
        float x0 = px((float)s.stockMinX), x1 = px((float)s.stockMaxX);
        float y0 = py((float)s.stockMinY), y1 = py((float)s.stockMaxY);
        line(t, x0, y0, x1, y0, sc, false, 5);
        line(t, x1, y0, x1, y1, sc, false, 5);
        line(t, x1, y1, x0, y1, sc, false, 5);
        line(t, x0, y1, x0, y0, sc, false, 5);
    }
    const uint16_t zc = rgb(ZERO);
    float zx = px(0), zy = py(0);
    line(t, zx - 7, zy, zx + 7, zy, zc, false);
    line(t, zx, zy - 7, zx, zy + 7, zc, false);
    if (s.hasProbe) {
        const uint16_t pc = rgb(PROBE);
        float cx = px(s.probeX), cy = py(s.probeY);
        const int N = 24;
        for (int i = 0; i < N; i++) {
            float a0 = i * 2 * (float)M_PI / N, a1 = (i + 1) * 2 * (float)M_PI / N;
            line(t, cx + 6 * cosf(a0), cy + 6 * sinf(a0), cx + 6 * cosf(a1), cy + 6 * sinf(a1), pc, true);
        }
    }
}

void PreviewCanvas::drawOutline(const Target &t) {
    gcode::OutlineResult r;
    if (PreviewService::outlineLoops(r) != gcode::Status::Ok || r.empty) return;
    const View v = view;
    // Corners are fixed point at the file's precision, in its units; the view is in mm
    double unit = PreviewService::summary().inch ? 25.4 : 1.0;
    for (int i = 0; i < r.precision; i++) unit /= 10;
    auto px = [&](double x) { return (float)((x * unit - v.ox) * v.scale); };
    auto py = [&](double y) { return (float)((height - 1) - (y * unit - v.oy) * v.scale); };
    const uint16_t c = rgb(OUTLINE);
    for (uint32_t k = 0; k < r.loopCount; k++) {
        uint32_t from = r.loopStarts[k], to = r.loopStarts[k + 1];
        if (to <= from) continue;
        // A loop closed back to its first corner; one corner (a lone hole) as a dot
        float x0 = px(r.corners[2 * from]), y0 = py(r.corners[2 * from + 1]);
        if (to - from == 1) {
            int x = (int)floorf(x0 + 0.5f), y = (int)floorf(y0 + 0.5f);
            for (int dy = -2; dy <= 2; dy++) {
                for (int dx = -2; dx <= 2; dx++) plot(t, x + dx, y + dy, c);
            }
            continue;
        }
        float lx = x0, ly = y0;
        for (uint32_t i = from + 1; i <= to; i++) {
            uint32_t j = i == to ? from : i;
            float x = px(r.corners[2 * j]), y = py(r.corners[2 * j + 1]);
            line(t, lx, ly, x, y, c, true);
            lx = x;
            ly = y;
        }
    }
}

void PreviewCanvas::draw() {
    if (!canvas) return;
    uint32_t start = millis();
    lv_draw_buf_t *buf = lv_canvas_get_draw_buf(canvas);
    Target t = {(uint16_t *)buf->data, (int)(buf->header.stride / 2), width, height};
    const uint16_t bg = rgb(BACKGROUND);
    for (int y = 0; y < height; y++) {
        uint16_t *row = t.pixels + y * t.stride;
        for (int x = 0; x < width; x++) row[x] = bg;
    }

    const SegmentList *list = PreviewService::segments();
    if (list && PreviewService::summary().hasJob) {
        drawMoves(t, 0, list->records(), outline ? dimColours() : jobColours());
        // Run mode: what is done over it
        if (run && !outline) drawMoves(t, 0, doneRecord, cutColours());
        drawOverlays(t);
        if (outline) drawOutline(t);
    }
    lv_obj_invalidate(canvas);
    placeMarker();
    drawMs = millis() - start;
}

void PreviewCanvas::setDone(uint32_t record) {
    if (record == doneRecord) return;
    const SegmentList *list = PreviewService::segments();
    if (!canvas || !list || !PreviewService::summary().hasJob) {
        doneRecord = record;
        return;
    }
    if (record < doneRecord) {
        // A new run: the whole picture again
        doneRecord = record;
        draw();
        return;
    }
    if (outline) {
        doneRecord = record;  // the outline check's run has no cut layer (14 §3)
        return;
    }
    lv_draw_buf_t *buf = lv_canvas_get_draw_buf(canvas);
    Target t = {(uint16_t *)buf->data, (int)(buf->header.stride / 2), width, height};
    drawMoves(t, doneRecord, record, cutColours());
    drawOverlays(t);
    doneRecord = record;
    lv_obj_invalidate(canvas);
}

void PreviewCanvas::setMarker(bool visible, float x, float y) {
    if (!marker) return;
    markerShown = visible;
    markerX = x;
    markerY = y;
    if (visible && zoomLevel > 1 && follow && !dragging) {
        // Following: the view centres on the tool when it comes near an edge
        float mx = (x - view.ox) * view.scale, my = (height - 1) - (y - view.oy) * view.scale;
        if (mx < width * FOLLOW_EDGE || mx > width * (1 - FOLLOW_EDGE) || my < height * FOLLOW_EDGE ||
            my > height * (1 - FOLLOW_EDGE)) {
            view.ox = x - (width * 0.5f) / view.scale;
            view.oy = y - (height * 0.5f) / view.scale;
            keepInView();
            draw();  // places the marker too
            return;
        }
    }
    placeMarker();
}

void PreviewCanvas::placeMarker() {
    if (!marker) return;
    float mx = (markerX - view.ox) * view.scale, my = (height - 1) - (markerY - view.oy) * view.scale;
    bool inside = markerShown && mx >= 0 && mx < width && my >= 0 && my < height;
    if (!inside) {
        lv_obj_add_flag(marker, LV_OBJ_FLAG_HIDDEN);
        return;
    }
    lv_obj_set_pos(marker, (int)floorf(mx + 0.5f) - MARKER_SIZE / 2, (int)floorf(my + 0.5f) - MARKER_SIZE / 2);
    lv_obj_clear_flag(marker, LV_OBJ_FLAG_HIDDEN);
}

void PreviewCanvas::restart(uint32_t record) {
    doneRecord = record;
    fit();
    draw();
}
