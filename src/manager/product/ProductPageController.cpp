#include "ProductPageController.h"

#include "ui/actions.h"
#include "ui/screens.h"
#include "ui/ui.h"
#include <Arduino.h>
#include <lvgl.h>

void ProductPageController::onConfirmClicked() {
  lv_obj_clear_flag(objects.product_loading, LV_OBJ_FLAG_HIDDEN);
}
void ProductPageController::onCancelClicked() {
  lv_obj_add_flag(objects.product_detail_panel, LV_OBJ_FLAG_HIDDEN);
}