#include "LockerPickupFlow.h"

#include <Arduino.h>
#include <cstring>

#include "BookingStorage.h"
#include "LockerAvailability.h"
#include "ui/eez-flow.h"
#include "ui/fonts.h"
#include "ui/screens.h"
#include "ui/vars.h"

namespace {

constexpr uint32_t MIN_AUTO_HOME_TIMEOUT_MS = 1000;
constexpr lv_style_selector_t MAIN_DEFAULT = LV_PART_MAIN;
constexpr lv_style_selector_t MAIN_PRESSED =
    static_cast<lv_style_selector_t>(LV_PART_MAIN) |
    static_cast<lv_style_selector_t>(LV_STATE_PRESSED);
constexpr lv_style_selector_t MAIN_DISABLED =
    static_cast<lv_style_selector_t>(LV_PART_MAIN) |
    static_cast<lv_style_selector_t>(LV_STATE_DISABLED);

const char *flowText(const eez::Value &value) {
  const char *text = value.getString();
  return text ? text : "";
}

lv_obj_t *findButtonByLabel(lv_obj_t *screen, const char *labelText) {
  if (screen == nullptr || labelText == nullptr) {
    return nullptr;
  }
  const uint32_t childCount = lv_obj_get_child_cnt(screen);
  for (uint32_t i = 0; i < childCount; ++i) {
    lv_obj_t *child = lv_obj_get_child(screen, i);
    if (child == nullptr || !lv_obj_check_type(child, &lv_btn_class)) {
      continue;
    }
    lv_obj_t *label = lv_obj_get_child(child, 0);
    if (label != nullptr && lv_obj_check_type(label, &lv_label_class)) {
      const char *text = lv_label_get_text(label);
      if (text != nullptr && std::strcmp(text, labelText) == 0) {
        return child;
      }
    }
  }
  return nullptr;
}

lv_obj_t *findFirstButton(lv_obj_t *screen) {
  if (screen == nullptr) {
    return nullptr;
  }
  const uint32_t childCount = lv_obj_get_child_cnt(screen);
  for (uint32_t i = 0; i < childCount; ++i) {
    lv_obj_t *child = lv_obj_get_child(screen, i);
    if (child != nullptr && lv_obj_check_type(child, &lv_btn_class)) {
      return child;
    }
  }
  return nullptr;
}

lv_obj_t *findLabelContainingRecursive(lv_obj_t *parent, const char *needle) {
  if (parent == nullptr || needle == nullptr) {
    return nullptr;
  }
  const uint32_t childCount = lv_obj_get_child_cnt(parent);
  for (uint32_t i = 0; i < childCount; ++i) {
    lv_obj_t *child = lv_obj_get_child(parent, i);
    if (child == nullptr) {
      continue;
    }
    if (lv_obj_check_type(child, &lv_label_class)) {
      const char *text = lv_label_get_text(child);
      if (text != nullptr && std::strstr(text, needle) != nullptr) {
        return child;
      }
    }
    lv_obj_t *nested = findLabelContainingRecursive(child, needle);
    if (nested != nullptr) {
      return nested;
    }
  }
  return nullptr;
}

bool isSixDigitPin(const char *pin) {
  return pin != nullptr && std::strlen(pin) == 6 &&
         std::strspn(pin, "0123456789") == 6;
}

} // namespace

LockerPickupFlow::LockerPickupFlow(Config config) : config_(config) {
  setAutoHomeTimeoutMs(config.autoHomeTimeoutMs);
}

void LockerPickupFlow::setAutoHomeTimeoutMs(uint32_t timeoutMs) {
  config_.autoHomeTimeoutMs =
      timeoutMs < MIN_AUTO_HOME_TIMEOUT_MS ? MIN_AUTO_HOME_TIMEOUT_MS : timeoutMs;
}

void LockerPickupFlow::begin(BookingStorage *bookingStorage,
                             LockerAvailability *lockerAvailability) {
  bookingStorage_ = bookingStorage;
  lockerAvailability_ = lockerAvailability;
  configurePickupPinScreen();
  configurePickupDoorScreen();
  configureEndRentalScreen();
  configurePickupDoneScreen();
}

void LockerPickupFlow::tick() {
  if (dismissErrorRequested_) {
    dismissErrorRequested_ = false;
    hideErrorOverlay();
    return;
  }

  if (unlockRequested_) {
    handleUnlockRequest();
    return;
  }

  if (doorClosedRequested_) {
    handleDoorClosedRequest();
    return;
  }

  if (endRentalRequested_) {
    handleEndRentalRequest();
    return;
  }

  if (keepRentalRequested_) {
    handleKeepRentalRequest();
    return;
  }

  if (lv_scr_act() == objects.loker_go_pickup_pin) {
    updateUnlockButtonState();
  }

  if (autoHomeActive_) {
    tickAutoHomeCountdown();
    return;
  }

  if (lv_scr_act() == objects.loker_go_pickup_done) {
    startAutoHomeCountdown();
  }
}

void LockerPickupFlow::openLockerForPickup(const char *lockerCode) {
  const char *code =
      (lockerCode != nullptr && *lockerCode != '\0') ? lockerCode : "UNKNOWN";
  Serial.printf("[LOCKER] Membuka loker %s untuk pengambilan\n", code);
}

void LockerPickupFlow::configurePickupPinScreen() {
  if (objects.loker_go_pickup_pin == nullptr) {
    return;
  }

  unlockButton_ = findButtonByLabel(objects.loker_go_pickup_pin, "Buka Loker");
  if (unlockButton_ == nullptr) {
    return;
  }

  lv_obj_set_style_bg_color(unlockButton_, lv_color_hex(0x15658f), MAIN_DEFAULT);
  lv_obj_set_style_bg_color(unlockButton_, lv_color_hex(0x114f71), MAIN_PRESSED);
  lv_obj_set_style_bg_color(unlockButton_, lv_color_hex(0x7799ac), MAIN_DISABLED);
  lv_obj_add_event_cb(unlockButton_, onUnlockClicked, LV_EVENT_CLICKED, this);

  unlockButtonEnabled_ = true; // Force initial sync to disabled.
  updateUnlockButtonState();
}

void LockerPickupFlow::configurePickupDoorScreen() {
  if (objects.loker_go_pickup_door == nullptr) {
    return;
  }

  doorClosedButton_ = findFirstButton(objects.loker_go_pickup_door);
  if (doorClosedButton_ == nullptr) {
    doorClosedButton_ = lv_btn_create(objects.loker_go_pickup_door);
    lv_obj_set_pos(doorClosedButton_, 16, 412);
    lv_obj_set_size(doorClosedButton_, 240, 48);
    lv_obj_clear_flag(
        doorClosedButton_,
        LV_OBJ_FLAG_CLICK_FOCUSABLE | LV_OBJ_FLAG_GESTURE_BUBBLE |
            LV_OBJ_FLAG_SCROLL_CHAIN_HOR | LV_OBJ_FLAG_SCROLL_CHAIN_VER |
            LV_OBJ_FLAG_SCROLL_ELASTIC | LV_OBJ_FLAG_SCROLL_MOMENTUM |
            LV_OBJ_FLAG_SCROLL_ON_FOCUS | LV_OBJ_FLAG_SCROLL_WITH_ARROW |
            LV_OBJ_FLAG_SNAPPABLE);
    lv_obj_set_style_bg_color(doorClosedButton_, lv_color_hex(0x15658f),
                              MAIN_DEFAULT);
    lv_obj_set_style_bg_opa(doorClosedButton_, 255, MAIN_DEFAULT);
    lv_obj_set_style_radius(doorClosedButton_, 11, MAIN_DEFAULT);
    lv_obj_set_style_border_width(doorClosedButton_, 0, MAIN_DEFAULT);
    lv_obj_set_style_shadow_width(doorClosedButton_, 0, MAIN_DEFAULT);
    lv_obj_set_style_outline_width(doorClosedButton_, 0, MAIN_DEFAULT);
    lv_obj_set_style_bg_color(doorClosedButton_, lv_color_hex(0x114f71),
                              MAIN_PRESSED);

    lv_obj_t *label = lv_label_create(doorClosedButton_);
    lv_obj_set_size(label, 234, LV_SIZE_CONTENT);
    lv_obj_center(label);
    lv_obj_set_style_text_color(label, lv_color_hex(0xffffff), MAIN_DEFAULT);
    lv_obj_set_style_text_font(label, &ui_font_inter18_bold, MAIN_DEFAULT);
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, MAIN_DEFAULT);
    lv_label_set_text_static(label, "Pintu Sudah Ditutup");
  }

  lv_obj_add_flag(doorClosedButton_,
                  LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_PRESS_LOCK);
  lv_obj_clear_state(doorClosedButton_, LV_STATE_DISABLED);
  lv_obj_add_event_cb(doorClosedButton_, onDoorClosedClicked, LV_EVENT_CLICKED,
                      this);
}

void LockerPickupFlow::configureEndRentalScreen() {
  if (objects.loker_go_end_rental == nullptr) {
    return;
  }

  endRentalButton_ =
      findButtonByLabel(objects.loker_go_end_rental, "Akhiri Penitipan");
  if (endRentalButton_ != nullptr) {
    lv_obj_add_flag(endRentalButton_,
                    LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_PRESS_LOCK);
    lv_obj_clear_state(endRentalButton_, LV_STATE_DISABLED);
    lv_obj_set_style_bg_color(endRentalButton_, lv_color_hex(0x15658f),
                              MAIN_DEFAULT);
    lv_obj_set_style_bg_color(endRentalButton_, lv_color_hex(0x114f71),
                              MAIN_PRESSED);
    lv_obj_add_event_cb(endRentalButton_, onEndRentalClicked, LV_EVENT_CLICKED,
                        this);
  }

  keepRentalButton_ =
      findButtonByLabel(objects.loker_go_end_rental, "Masih Pakai Loker");
  if (keepRentalButton_ != nullptr) {
    lv_obj_add_flag(keepRentalButton_,
                    LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_PRESS_LOCK);
    lv_obj_clear_state(keepRentalButton_, LV_STATE_DISABLED);
    lv_obj_set_style_bg_color(keepRentalButton_, lv_color_hex(0xffffff),
                              MAIN_DEFAULT);
    lv_obj_set_style_bg_color(keepRentalButton_, lv_color_hex(0xdcecf6),
                              MAIN_PRESSED);
    lv_obj_add_event_cb(keepRentalButton_, onKeepRentalClicked,
                        LV_EVENT_CLICKED, this);
  }
}

void LockerPickupFlow::configurePickupDoneScreen() {
  if (objects.loker_go_pickup_done == nullptr) {
    return;
  }

  countdownLabel_ =
      findLabelContainingRecursive(objects.loker_go_pickup_done, "detik");
  if (countdownLabel_ == nullptr) {
    countdownLabel_ = lv_label_create(objects.loker_go_pickup_done);
    lv_obj_set_pos(countdownLabel_, 16, 356);
    lv_obj_set_size(countdownLabel_, 240, 24);
    lv_obj_clear_flag(countdownLabel_, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_text_color(countdownLabel_, lv_color_hex(0x415970),
                                MAIN_DEFAULT);
    lv_obj_set_style_text_font(countdownLabel_, &lv_font_montserrat_14,
                               MAIN_DEFAULT);
    lv_obj_set_style_text_align(countdownLabel_, LV_TEXT_ALIGN_CENTER,
                                MAIN_DEFAULT);
    lv_obj_set_style_bg_opa(countdownLabel_, 0, MAIN_DEFAULT);
  }

  lastDisplayedSeconds_ = UINT32_MAX;
  updateCountdownLabel((config_.autoHomeTimeoutMs + 999UL) / 1000UL);
}

void LockerPickupFlow::updateUnlockButtonState() {
  if (unlockButton_ == nullptr) {
    return;
  }

  const auto pinValue =
      eez::flow::getGlobalVariable(FLOW_GLOBAL_VARIABLE_LOKERGO_PIN_AMBIL);
  const bool shouldEnable = isSixDigitPin(flowText(pinValue));
  if (shouldEnable == unlockButtonEnabled_) {
    return;
  }

  unlockButtonEnabled_ = shouldEnable;
  if (shouldEnable) {
    lv_obj_add_flag(unlockButton_,
                    LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_PRESS_LOCK);
    lv_obj_clear_state(unlockButton_, LV_STATE_DISABLED);
  } else {
    lv_obj_clear_flag(unlockButton_,
                      LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_PRESS_LOCK);
    lv_obj_add_state(unlockButton_, LV_STATE_DISABLED);
  }
}

void LockerPickupFlow::handleUnlockRequest() {
  unlockRequested_ = false;
  if (lv_scr_act() != objects.loker_go_pickup_pin) {
    return;
  }

  const auto lockerValue =
      eez::flow::getGlobalVariable(FLOW_GLOBAL_VARIABLE_LOKERGO_LOKER);
  const auto pinValue =
      eez::flow::getGlobalVariable(FLOW_GLOBAL_VARIABLE_LOKERGO_PIN_AMBIL);
  const char *locker = flowText(lockerValue);
  const char *pin = flowText(pinValue);

  if (!isSixDigitPin(pin)) {
    return;
  }

  const bool pinValid =
      bookingStorage_ != nullptr && bookingStorage_->verifyPin(locker, pin);
  eez::flow::setGlobalVariable(FLOW_GLOBAL_VARIABLE_LOKERGO_PIN_AMBIL,
                               eez::StringValue(""));
  updateUnlockButtonState();

  if (!pinValid) {
    Serial.printf("[PICKUP] PIN salah untuk loker %s\n", locker);
    showPinErrorOverlay(locker);
    return;
  }

  Serial.printf("[PICKUP] PIN valid untuk loker %s\n", locker);
  openLockerForPickup(locker);
  navigateToScreen(SCREEN_ID_LOKER_GO_PICKUP_DOOR);
}

void LockerPickupFlow::handleDoorClosedRequest() {
  doorClosedRequested_ = false;
  if (lv_scr_act() != objects.loker_go_pickup_door) {
    return;
  }

  const auto lockerValue =
      eez::flow::getGlobalVariable(FLOW_GLOBAL_VARIABLE_LOKERGO_LOKER);
  Serial.printf("[PICKUP] Pintu loker %s dikonfirmasi ditutup\n",
                flowText(lockerValue));
  navigateToScreen(SCREEN_ID_LOKER_GO_END_RENTAL);
}

void LockerPickupFlow::handleEndRentalRequest() {
  endRentalRequested_ = false;
  if (lv_scr_act() != objects.loker_go_end_rental) {
    return;
  }

  const auto lockerValue =
      eez::flow::getGlobalVariable(FLOW_GLOBAL_VARIABLE_LOKERGO_LOKER);
  const char *locker = flowText(lockerValue);

  if (bookingStorage_ != nullptr) {
    bookingStorage_->clearBooking(locker);
  }
  if (lockerAvailability_ != nullptr) {
    lockerAvailability_->syncFromStorage();
  }

  Serial.printf("[PICKUP] Penitipan loker %s diakhiri\n", locker);
  startAutoHomeCountdown();
  navigateToScreen(SCREEN_ID_LOKER_GO_PICKUP_DONE);
}

void LockerPickupFlow::handleKeepRentalRequest() {
  keepRentalRequested_ = false;
  if (lv_scr_act() != objects.loker_go_end_rental) {
    return;
  }

  const auto lockerValue =
      eez::flow::getGlobalVariable(FLOW_GLOBAL_VARIABLE_LOKERGO_LOKER);
  Serial.printf("[PICKUP] Penitipan loker %s tetap aktif\n",
                flowText(lockerValue));
  clearSessionVariables();
  navigateToScreen(SCREEN_ID_BERANDA);
}

void LockerPickupFlow::startAutoHomeCountdown() {
  autoHomeActive_ = true;
  seenPickupDoneScreen_ = (lv_scr_act() == objects.loker_go_pickup_done);
  pickupDoneStartedAtMs_ = millis();
  lastDisplayedSeconds_ = UINT32_MAX;
  updateCountdownLabel((config_.autoHomeTimeoutMs + 999UL) / 1000UL);
}

void LockerPickupFlow::stopAutoHomeCountdown() {
  autoHomeActive_ = false;
  seenPickupDoneScreen_ = false;
}

void LockerPickupFlow::tickAutoHomeCountdown() {
  if (lv_scr_act() == objects.loker_go_pickup_done) {
    seenPickupDoneScreen_ = true;
  } else if (seenPickupDoneScreen_) {
    stopAutoHomeCountdown();
    return;
  }

  const uint32_t elapsedMs = millis() - pickupDoneStartedAtMs_;
  const uint32_t remainingMs = elapsedMs >= config_.autoHomeTimeoutMs
                                   ? 0
                                   : (config_.autoHomeTimeoutMs - elapsedMs);
  updateCountdownLabel((remainingMs + 999UL) / 1000UL);

  if (elapsedMs >= config_.autoHomeTimeoutMs) {
    Serial.printf("[PICKUP] Auto kembali ke Beranda setelah %lu ms\n",
                  static_cast<unsigned long>(elapsedMs));
    stopAutoHomeCountdown();
    clearSessionVariables();
    navigateToScreen(SCREEN_ID_BERANDA);
  }
}

void LockerPickupFlow::updateCountdownLabel(uint32_t remainingSeconds) {
  if (countdownLabel_ == nullptr || remainingSeconds == lastDisplayedSeconds_) {
    return;
  }
  lastDisplayedSeconds_ = remainingSeconds;
  char text[48];
  snprintf(text, sizeof(text), "Kembali ke Beranda dalam %lu detik",
           static_cast<unsigned long>(remainingSeconds));
  lv_label_set_text(countdownLabel_, text);
}

void LockerPickupFlow::showPinErrorOverlay(const char *lockerCode) {
  hideErrorOverlay();

  errorOverlay_ = lv_obj_create(lv_layer_top());
  lv_obj_set_size(errorOverlay_, LV_PCT(100), LV_PCT(100));
  lv_obj_set_pos(errorOverlay_, 0, 0);
  lv_obj_add_flag(errorOverlay_, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_clear_flag(errorOverlay_, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_bg_color(errorOverlay_, lv_color_hex(0x152534), 0);
  lv_obj_set_style_bg_opa(errorOverlay_, 140, 0);
  lv_obj_set_style_border_width(errorOverlay_, 0, 0);
  lv_obj_set_style_radius(errorOverlay_, 0, 0);
  lv_obj_set_style_pad_all(errorOverlay_, 0, 0);

  lv_obj_t *card = lv_obj_create(errorOverlay_);
  lv_obj_set_size(card, 228, LV_SIZE_CONTENT);
  lv_obj_center(card);
  lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_bg_color(card, lv_color_hex(0xffffff), 0);
  lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(card, 14, 0);
  lv_obj_set_style_border_width(card, 1, 0);
  lv_obj_set_style_border_color(card, lv_color_hex(0xcedfeb), 0);
  lv_obj_set_style_shadow_width(card, 16, 0);
  lv_obj_set_style_shadow_opa(card, 40, 0);
  lv_obj_set_style_pad_all(card, 20, 0);
  lv_obj_set_style_pad_row(card, 12, 0);
  lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(card, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                        LV_FLEX_ALIGN_CENTER);

  lv_obj_t *title = lv_label_create(card);
  lv_label_set_text_static(title, "PIN Salah");
  lv_obj_set_width(title, 188);
  lv_obj_set_style_text_font(title, &ui_font_inter18_bold, 0);
  lv_obj_set_style_text_color(title, lv_color_hex(0xc62828), 0);
  lv_obj_set_style_text_align(title, LV_TEXT_ALIGN_CENTER, 0);

  char message[96];
  snprintf(message, sizeof(message),
           "PIN tidak cocok untuk loker %s. Silakan periksa dan coba lagi.",
           (lockerCode != nullptr && *lockerCode != '\0') ? lockerCode : "");
  lv_obj_t *desc = lv_label_create(card);
  lv_label_set_text(desc, message);
  lv_obj_set_width(desc, 188);
  lv_label_set_long_mode(desc, LV_LABEL_LONG_WRAP);
  lv_obj_set_style_text_font(desc, &lv_font_montserrat_12, 0);
  lv_obj_set_style_text_color(desc, lv_color_hex(0x415970), 0);
  lv_obj_set_style_text_align(desc, LV_TEXT_ALIGN_CENTER, 0);

  lv_obj_t *okBtn = lv_btn_create(card);
  lv_obj_set_size(okBtn, 188, 40);
  lv_obj_set_style_bg_color(okBtn, lv_color_hex(0x15658f), MAIN_DEFAULT);
  lv_obj_set_style_bg_color(okBtn, lv_color_hex(0x114f71), MAIN_PRESSED);
  lv_obj_set_style_border_width(okBtn, 0, MAIN_DEFAULT);
  lv_obj_set_style_radius(okBtn, 10, MAIN_DEFAULT);
  lv_obj_set_style_shadow_width(okBtn, 0, MAIN_DEFAULT);
  lv_obj_add_event_cb(okBtn, onErrorDismissClicked, LV_EVENT_CLICKED, this);

  lv_obj_t *okLabel = lv_label_create(okBtn);
  lv_label_set_text_static(okLabel, "Coba Lagi");
  lv_obj_set_style_text_font(okLabel, &lv_font_montserrat_14, 0);
  lv_obj_set_style_text_color(okLabel, lv_color_hex(0xffffff), 0);
  lv_obj_center(okLabel);
}

void LockerPickupFlow::hideErrorOverlay() {
  if (errorOverlay_ != nullptr) {
    lv_obj_del(errorOverlay_);
    errorOverlay_ = nullptr;
  }
}

void LockerPickupFlow::clearSessionVariables() const {
  eez::flow::setGlobalVariable(FLOW_GLOBAL_VARIABLE_LOKERGO_HP,
                               eez::StringValue(""));
  eez::flow::setGlobalVariable(FLOW_GLOBAL_VARIABLE_LOKERGO_PIN_BARU,
                               eez::StringValue(""));
  eez::flow::setGlobalVariable(FLOW_GLOBAL_VARIABLE_LOKERGO_PIN_ULANG,
                               eez::StringValue(""));
  eez::flow::setGlobalVariable(FLOW_GLOBAL_VARIABLE_LOKERGO_PIN_AMBIL,
                               eez::StringValue(""));
}

void LockerPickupFlow::navigateToScreen(int16_t screenId) {
  if (eez::flow::replacePageHook != nullptr) {
    eez::flow::replacePageHook(screenId, LV_SCR_LOAD_ANIM_NONE, 0, 0);
  }
}

void LockerPickupFlow::onUnlockClicked(lv_event_t *event) {
  auto *flow = static_cast<LockerPickupFlow *>(lv_event_get_user_data(event));
  if (flow != nullptr) {
    flow->unlockRequested_ = true;
  }
}

void LockerPickupFlow::onDoorClosedClicked(lv_event_t *event) {
  auto *flow = static_cast<LockerPickupFlow *>(lv_event_get_user_data(event));
  if (flow != nullptr) {
    flow->doorClosedRequested_ = true;
  }
}

void LockerPickupFlow::onEndRentalClicked(lv_event_t *event) {
  auto *flow = static_cast<LockerPickupFlow *>(lv_event_get_user_data(event));
  if (flow != nullptr) {
    flow->endRentalRequested_ = true;
  }
}

void LockerPickupFlow::onKeepRentalClicked(lv_event_t *event) {
  auto *flow = static_cast<LockerPickupFlow *>(lv_event_get_user_data(event));
  if (flow != nullptr) {
    flow->keepRentalRequested_ = true;
  }
}

void LockerPickupFlow::onErrorDismissClicked(lv_event_t *event) {
  auto *flow = static_cast<LockerPickupFlow *>(lv_event_get_user_data(event));
  if (flow != nullptr) {
    flow->dismissErrorRequested_ = true;
  }
}
