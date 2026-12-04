#pragma once

#include <lvgl.h>

// A generator's form (specs/10-new-jobs.md §4), over the Job screen's content (800 x 360), built
// from the generator's data. Opened from the picker's New job card.
namespace NewJobForm {

void create(lv_obj_t *parent);  // hidden until open()
void open(int gen);
bool isOpen();
// Call while the Job screen is visible; true once when Create has made the job and chosen it
// (the form has closed; the caller closes the picker)
bool update();

}  // namespace NewJobForm
