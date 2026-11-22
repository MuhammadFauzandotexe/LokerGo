#include "EEZAction.h"
#include "Arduino.h"
#include "manager/product/ProductPageController.h"

extern "C" void action_on_product_selected_cancel(lv_event_t *e) {
  (void)e;
  Serial.println("[ADAPTER] action_on_product_selected_cancel");
  ProductPageController::onCancelClicked();
}

extern "C" void action_on_product_selected_confirm(lv_event_t *e) {
  (void)e;
  Serial.println("[ADAPTER] action_on_product_selected_confirm");
  ProductPageController::onConfirmClicked();
}
