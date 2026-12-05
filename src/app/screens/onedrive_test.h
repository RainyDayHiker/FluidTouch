#pragma once

#include <lvgl.h>

// Test screen for spike S5 (specs/06-test-and-spikes.md, S5 procedure; D116), opened from
// Settings > Tools. Throwaway code: removed when the inbox is built (M9).
namespace OneDriveTest {

void open(lv_obj_t *parent);
// Call while the Settings screen is visible
void update();

}  // namespace OneDriveTest
