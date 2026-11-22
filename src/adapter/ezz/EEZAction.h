#ifndef EEZ_ACTION_H
#define EEZ_ACTION_H

#include <lvgl.h>

#ifdef __cplusplus
extern "C" {
#endif

void action_on_product_selected_cancel(lv_event_t *e);

void action_on_product_selected_confirm(lv_event_t *e);

#ifdef __cplusplus
}
#endif

#endif