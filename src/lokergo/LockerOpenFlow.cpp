#include "LockerOpenFlow.h"

#include <Arduino.h>
#include <cstring>
#include <time.h>

#include "BookingStorage.h"
#include "ui/eez-flow.h"
#include "ui/screens.h"
#include "ui/vars.h"

namespace {

constexpr uint32_t MIN_AUTO_HOME_TIMEOUT_MS = 1000;
constexpr lv_style_selector_t MAIN_DEFAULT = LV_PART_MAIN;
constexpr lv_style_selector_t MAIN_PRESSED =
    static_cast<lv_style_selector_t>(LV_PART_MAIN) |
    static_cast<lv_style_selector_t>(LV_STATE_PRESSED);

const char *flowText(const eez::Value &value) {
  const char *text = value.getString();
  return text ? text : "";
}

void replaceLabelTextRecursive(lv_obj_t *parent, const char *fromText,
                               const char *toText) {
  if (parent == nullptr) {
    return;
  }
  const uint32_t childCount = lv_obj_get_child_cnt(parent);
  for (uint32_t i = 0; i < childCount; ++i) {
    lv_obj_t *child = lv_obj_get_child(parent, i);
    if (child == nullptr) {
      continue;
    }
    if (lv_obj_check_type(child, &lv_label_class)) {
      const char *text = lv_label_get_text(child);
      if (text != nullptr && std::strcmp(text, fromText) == 0) {
        lv_label_set_text(child, toText);
      }
    }
    replaceLabelTextRecursive(child, fromText, toText);
  }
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

} // namespace

LockerOpenFlow::LockerOpenFlow(Config config) : config_(config) {
  setAutoHomeTimeoutMs(config.autoHomeTimeoutMs);
}

void LockerOpenFlow::setAutoHomeTimeoutMs(uint32_t timeoutMs) {
  config_.autoHomeTimeoutMs =
      timeoutMs < MIN_AUTO_HOME_TIMEOUT_MS ? MIN_AUTO_HOME_TIMEOUT_MS : timeoutMs;
}

void LockerOpenFlow::begin(BookingStorage *bookingStorage) {
  bookingStorage_ = bookingStorage;
  configureOpenLockerScreen();
  configureDepositDoneScreen();
}

void LockerOpenFlow::tick() {
  if (openLockerRequested_) {
    handleOpenLockerRequest();
    return;
  }

  if (autoHomeActive_) {
    tickAutoHomeCountdown();
    return;
  }

  if (lv_scr_act() == objects.loker_go_deposit_done) {
    startAutoHomeCountdown();
  }
}

void LockerOpenFlow::openLocker(const char *lockerCode) {
  const char *code =
      (lockerCode != nullptr && *lockerCode != '\0') ? lockerCode : "UNKNOWN";
  Serial.printf("[LOCKER] Membuka loker %s\n", code);
  if (bookingStorage_ != nullptr) {
    bookingStorage_->markOpened(code, static_cast<int64_t>(time(nullptr)));
  }
}

void LockerOpenFlow::configureOpenLockerScreen() {
  if (objects.payment_success_page == nullptr) {
    return;
  }

  replaceLabelTextRecursive(
      objects.payment_success_page,
      "Masukkan barang Anda,\nlalu tutup pintu dengan rapat.",
      "Tekan tombol di bawah untuk\nmembuka pintu loker Anda.");
  replaceLabelTextRecursive(objects.payment_success_page,
                            "Menunggu pintu ditutup...", "Loker siap dibuka");

  openLockerButton_ = findFirstButton(objects.payment_success_page);
  if (openLockerButton_ == nullptr) {
    return;
  }

  lv_obj_add_flag(openLockerButton_,
                  LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_PRESS_LOCK);
  lv_obj_clear_state(openLockerButton_, LV_STATE_DISABLED);
  lv_obj_set_style_bg_color(openLockerButton_, lv_color_hex(0x15658f),
                            MAIN_DEFAULT);
  lv_obj_set_style_bg_color(openLockerButton_, lv_color_hex(0x114f71),
                            MAIN_PRESSED);

  lv_obj_t *label = lv_obj_get_child(openLockerButton_, 0);
  if (label != nullptr && lv_obj_check_type(label, &lv_label_class)) {
    lv_label_set_text(label, "Buka Loker");
    lv_obj_set_style_text_color(label, lv_color_hex(0xffffff), MAIN_DEFAULT);
  }

  lv_obj_add_event_cb(openLockerButton_, onOpenLockerClicked, LV_EVENT_CLICKED,
                      this);
}

void LockerOpenFlow::configureDepositDoneScreen() {
  if (objects.loker_go_deposit_done == nullptr) {
    return;
  }

  replaceLabelTextRecursive(objects.loker_go_deposit_done, "Penitipan selesai",
                            "Loker berhasil dibuka");
  replaceLabelTextRecursive(
      objects.loker_go_deposit_done,
      "Gunakan PIN Anda untuk\nmembuka loker ini kembali.",
      "Masukkan barang Anda lalu tutup\npintu loker dengan rapat.");

  countdownLabel_ =
      findLabelContainingRecursive(objects.loker_go_deposit_done, "detik");
  if (countdownLabel_ == nullptr) {
    countdownLabel_ = lv_label_create(objects.loker_go_deposit_done);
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

void LockerOpenFlow::handleOpenLockerRequest() {
  openLockerRequested_ = false;
  if (lv_scr_act() != objects.payment_success_page) {
    return;
  }

  const auto lockerValue =
      eez::flow::getGlobalVariable(FLOW_GLOBAL_VARIABLE_LOKERGO_LOKER);
  openLocker(flowText(lockerValue));

  startAutoHomeCountdown();
  if (eez::flow::replacePageHook != nullptr) {
    eez::flow::replacePageHook(SCREEN_ID_LOKER_GO_DEPOSIT_DONE,
                               LV_SCR_LOAD_ANIM_NONE, 0, 0);
  }
}

void LockerOpenFlow::startAutoHomeCountdown() {
  autoHomeActive_ = true;
  seenDepositDoneScreen_ = (lv_scr_act() == objects.loker_go_deposit_done);
  depositDoneStartedAtMs_ = millis();
  lastDisplayedSeconds_ = UINT32_MAX;
  updateCountdownLabel((config_.autoHomeTimeoutMs + 999UL) / 1000UL);
}

void LockerOpenFlow::stopAutoHomeCountdown() {
  autoHomeActive_ = false;
  seenDepositDoneScreen_ = false;
}

void LockerOpenFlow::tickAutoHomeCountdown() {
  if (lv_scr_act() == objects.loker_go_deposit_done) {
    seenDepositDoneScreen_ = true;
  } else if (seenDepositDoneScreen_) {
    stopAutoHomeCountdown();
    return;
  }

  const uint32_t elapsedMs = millis() - depositDoneStartedAtMs_;
  const uint32_t remainingMs = elapsedMs >= config_.autoHomeTimeoutMs
                                   ? 0
                                   : (config_.autoHomeTimeoutMs - elapsedMs);
  updateCountdownLabel((remainingMs + 999UL) / 1000UL);

  if (elapsedMs >= config_.autoHomeTimeoutMs) {
    Serial.printf("[LOCKER] Auto kembali ke Beranda setelah %lu ms\n",
                  static_cast<unsigned long>(elapsedMs));
    stopAutoHomeCountdown();
    navigateToHome();
  }
}

void LockerOpenFlow::updateCountdownLabel(uint32_t remainingSeconds) {
  if (countdownLabel_ == nullptr || remainingSeconds == lastDisplayedSeconds_) {
    return;
  }
  lastDisplayedSeconds_ = remainingSeconds;
  char text[48];
  snprintf(text, sizeof(text), "Kembali ke Beranda dalam %lu detik",
           static_cast<unsigned long>(remainingSeconds));
  lv_label_set_text(countdownLabel_, text);
}

void LockerOpenFlow::navigateToHome() {
  eez::flow::setGlobalVariable(FLOW_GLOBAL_VARIABLE_LOKERGO_HP,
                               eez::StringValue(""));
  eez::flow::setGlobalVariable(FLOW_GLOBAL_VARIABLE_LOKERGO_PIN_BARU,
                               eez::StringValue(""));
  eez::flow::setGlobalVariable(FLOW_GLOBAL_VARIABLE_LOKERGO_PIN_ULANG,
                               eez::StringValue(""));
  eez::flow::setGlobalVariable(FLOW_GLOBAL_VARIABLE_LOKERGO_PIN_AMBIL,
                               eez::StringValue(""));
  if (eez::flow::replacePageHook != nullptr) {
    eez::flow::replacePageHook(SCREEN_ID_BERANDA, LV_SCR_LOAD_ANIM_NONE, 0, 0);
  }
}

void LockerOpenFlow::onOpenLockerClicked(lv_event_t *event) {
  auto *flow = static_cast<LockerOpenFlow *>(lv_event_get_user_data(event));
  if (flow != nullptr) {
    flow->openLockerRequested_ = true;
  }
}
