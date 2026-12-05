#include "LockerAvailability.h"

#include <Arduino.h>
#include <cstring>

#include "BookingStorage.h"
#include "ui/eez-flow.h"
#include "ui/screens.h"
#include "ui/vars.h"

namespace {

constexpr const char *LOCKER_CODES[LockerAvailability::LOCKER_COUNT] = {
    "L01",
    "L02",
    "L03",
    "L04",
};

constexpr lv_style_selector_t MAIN_DEFAULT = LV_PART_MAIN;
constexpr lv_style_selector_t MAIN_PRESSED =
    static_cast<lv_style_selector_t>(LV_PART_MAIN) |
    static_cast<lv_style_selector_t>(LV_STATE_PRESSED);

int lockerIndexFromCode(const char *code) {
  if (code == nullptr) {
    return -1;
  }
  for (uint8_t i = 0; i < LockerAvailability::LOCKER_COUNT; ++i) {
    if (std::strcmp(code, LOCKER_CODES[i]) == 0) {
      return static_cast<int>(i);
    }
  }
  return -1;
}

bool endsWith(const char *text, const char *suffix) {
  if (text == nullptr || suffix == nullptr) {
    return false;
  }
  const size_t textLen = std::strlen(text);
  const size_t suffixLen = std::strlen(suffix);
  if (textLen < suffixLen) {
    return false;
  }
  return std::strcmp(text + (textLen - suffixLen), suffix) == 0;
}

lv_obj_t *findSummaryLabelRecursive(lv_obj_t *parent) {
  if (parent == nullptr) {
    return nullptr;
  }
  const uint32_t childCount = lv_obj_get_child_cnt(parent);
  for (uint32_t i = 0; i < childCount; ++i) {
    lv_obj_t *child = lv_obj_get_child(parent, i);
    if (child == nullptr) {
      continue;
    }
    if (lv_obj_check_type(child, &lv_label_class) &&
        endsWith(lv_label_get_text(child), "loker tersedia")) {
      return child;
    }
    lv_obj_t *nested = findSummaryLabelRecursive(child);
    if (nested != nullptr) {
      return nested;
    }
  }
  return nullptr;
}

} // namespace

void LockerAvailability::begin(const BookingStorage *storage) {
  storage_ = storage;
  discoverDepositCards();
  discoverPickupCards();
  discoverBerandaSummary();
  syncFromStorage();
}

void LockerAvailability::syncFromStorage() {
  for (uint8_t i = 0; i < LOCKER_COUNT; ++i) {
    occupied_[i] = storage_ != nullptr ? storage_->hasBooking(i) : false;
  }
  syncUi();
}

void LockerAvailability::setOccupied(uint8_t index, bool occupied) {
  if (index >= LOCKER_COUNT) {
    return;
  }
  occupied_[index] = occupied;
  applyDepositCardState(index);
  applyPickupCardState(index);
  updateBerandaSummary();
}

bool LockerAvailability::isOccupied(uint8_t index) const {
  return index < LOCKER_COUNT ? occupied_[index] : false;
}

uint8_t LockerAvailability::availableCount() const {
  uint8_t count = 0;
  for (uint8_t i = 0; i < LOCKER_COUNT; ++i) {
    if (!occupied_[i]) {
      ++count;
    }
  }
  return count;
}

void LockerAvailability::discoverDepositCards() {
  if (objects.room_selection_page == nullptr) {
    return;
  }

  const uint32_t childCount = lv_obj_get_child_cnt(objects.room_selection_page);
  for (uint32_t i = 0; i < childCount; ++i) {
    lv_obj_t *btn = lv_obj_get_child(objects.room_selection_page, i);
    if (btn == nullptr || !lv_obj_check_type(btn, &lv_btn_class) ||
        lv_obj_get_child_cnt(btn) < 2) {
      continue;
    }

    lv_obj_t *codeLabel = lv_obj_get_child(btn, 0);
    lv_obj_t *statusLabel = lv_obj_get_child(btn, 1);
    if (codeLabel == nullptr || statusLabel == nullptr ||
        !lv_obj_check_type(codeLabel, &lv_label_class) ||
        !lv_obj_check_type(statusLabel, &lv_label_class)) {
      continue;
    }

    const int index = lockerIndexFromCode(lv_label_get_text(codeLabel));
    if (index < 0) {
      continue;
    }

    const bool hadNoFlowClickHandler =
        !lv_obj_has_flag(btn, LV_OBJ_FLAG_CLICKABLE);
    depositCards_[index] = LockerCard{btn, codeLabel, statusLabel};
    if (hadNoFlowClickHandler) {
      lv_obj_add_event_cb(
          btn, onDepositLockerClicked, LV_EVENT_CLICKED,
          reinterpret_cast<void *>(static_cast<intptr_t>(index)));
    }
  }
}

void LockerAvailability::discoverPickupCards() {
  if (objects.loker_go_pickup_locker == nullptr) {
    return;
  }

  const uint32_t childCount =
      lv_obj_get_child_cnt(objects.loker_go_pickup_locker);
  for (uint32_t i = 0; i < childCount; ++i) {
    lv_obj_t *btn = lv_obj_get_child(objects.loker_go_pickup_locker, i);
    if (btn == nullptr || !lv_obj_check_type(btn, &lv_btn_class) ||
        lv_obj_get_child_cnt(btn) < 2) {
      continue;
    }

    lv_obj_t *codeLabel = lv_obj_get_child(btn, 0);
    lv_obj_t *statusLabel = lv_obj_get_child(btn, 1);
    if (codeLabel == nullptr || statusLabel == nullptr ||
        !lv_obj_check_type(codeLabel, &lv_label_class) ||
        !lv_obj_check_type(statusLabel, &lv_label_class)) {
      continue;
    }

    const int index = lockerIndexFromCode(lv_label_get_text(codeLabel));
    if (index < 0) {
      continue;
    }

    const bool hadNoFlowClickHandler =
        !lv_obj_has_flag(btn, LV_OBJ_FLAG_CLICKABLE);
    pickupCards_[index] = LockerCard{btn, codeLabel, statusLabel};
    if (hadNoFlowClickHandler) {
      lv_obj_add_event_cb(
          btn, onPickupLockerClicked, LV_EVENT_CLICKED,
          reinterpret_cast<void *>(static_cast<intptr_t>(index)));
    }
  }
}

void LockerAvailability::discoverBerandaSummary() {
  berandaSummaryLabel_ = findSummaryLabelRecursive(objects.beranda);
}

void LockerAvailability::syncUi() {
  for (uint8_t i = 0; i < LOCKER_COUNT; ++i) {
    applyDepositCardState(i);
    applyPickupCardState(i);
  }
  updateBerandaSummary();
}

void LockerAvailability::applyDepositCardState(uint8_t index) {
  const LockerCard &card = depositCards_[index];
  if (card.button == nullptr || card.codeLabel == nullptr ||
      card.statusLabel == nullptr) {
    return;
  }

  if (occupied_[index]) {
    lv_obj_clear_flag(card.button, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_PRESS_LOCK);
    lv_obj_add_state(card.button, LV_STATE_DISABLED);
    lv_obj_set_style_bg_color(card.button, lv_color_hex(0xe8edf1), MAIN_DEFAULT);
    lv_obj_set_style_text_color(card.codeLabel, lv_color_hex(0x415970),
                                MAIN_DEFAULT);
    lv_obj_set_style_text_color(card.statusLabel, lv_color_hex(0x415970),
                                MAIN_DEFAULT);
    lv_label_set_text(card.statusLabel, "Terisi");
  } else {
    lv_obj_add_flag(card.button, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_PRESS_LOCK);
    lv_obj_clear_state(card.button, LV_STATE_DISABLED);
    lv_obj_set_style_bg_color(card.button, lv_color_hex(0xffffff), MAIN_DEFAULT);
    lv_obj_set_style_bg_color(card.button, lv_color_hex(0xdcecf6), MAIN_PRESSED);
    lv_obj_set_style_text_color(card.codeLabel, lv_color_hex(0x152534),
                                MAIN_DEFAULT);
    lv_obj_set_style_text_color(card.statusLabel, lv_color_hex(0x166b43),
                                MAIN_DEFAULT);
    lv_label_set_text(card.statusLabel, "Tersedia");
  }
}

void LockerAvailability::applyPickupCardState(uint8_t index) {
  const LockerCard &card = pickupCards_[index];
  if (card.button == nullptr || card.codeLabel == nullptr ||
      card.statusLabel == nullptr) {
    return;
  }

  if (occupied_[index]) {
    lv_obj_add_flag(card.button, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_PRESS_LOCK);
    lv_obj_clear_state(card.button, LV_STATE_DISABLED);
    lv_obj_set_style_bg_color(card.button, lv_color_hex(0xffffff), MAIN_DEFAULT);
    lv_obj_set_style_bg_color(card.button, lv_color_hex(0xdcecf6), MAIN_PRESSED);
    lv_obj_set_style_text_color(card.codeLabel, lv_color_hex(0x152534),
                                MAIN_DEFAULT);
    lv_obj_set_style_text_color(card.statusLabel, lv_color_hex(0x08649d),
                                MAIN_DEFAULT);
    lv_label_set_text(card.statusLabel, "Dipakai");
  } else {
    lv_obj_clear_flag(card.button, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_PRESS_LOCK);
    lv_obj_add_state(card.button, LV_STATE_DISABLED);
    lv_obj_set_style_bg_color(card.button, lv_color_hex(0xe8edf1), MAIN_DEFAULT);
    lv_obj_set_style_text_color(card.codeLabel, lv_color_hex(0x415970),
                                MAIN_DEFAULT);
    lv_obj_set_style_text_color(card.statusLabel, lv_color_hex(0x415970),
                                MAIN_DEFAULT);
    lv_label_set_text(card.statusLabel, "Kosong");
  }
}

void LockerAvailability::updateBerandaSummary() {
  if (berandaSummaryLabel_ == nullptr) {
    return;
  }
  char text[24];
  snprintf(text, sizeof(text), "%u loker tersedia",
           static_cast<unsigned>(availableCount()));
  lv_label_set_text(berandaSummaryLabel_, text);
}

void LockerAvailability::onDepositLockerClicked(lv_event_t *event) {
  const int index =
      static_cast<int>(reinterpret_cast<intptr_t>(lv_event_get_user_data(event)));
  if (index < 0 || index >= LOCKER_COUNT) {
    return;
  }
  eez::flow::setGlobalVariable(FLOW_GLOBAL_VARIABLE_LOKERGO_HP,
                               eez::StringValue(""));
  eez::flow::setGlobalVariable(FLOW_GLOBAL_VARIABLE_LOKERGO_PIN_BARU,
                               eez::StringValue(""));
  eez::flow::setGlobalVariable(FLOW_GLOBAL_VARIABLE_LOKERGO_PIN_ULANG,
                               eez::StringValue(""));
  eez::flow::setGlobalVariable(FLOW_GLOBAL_VARIABLE_LOKERGO_LOKER,
                               eez::StringValue(LOCKER_CODES[index]));
  if (eez::flow::replacePageHook != nullptr) {
    eez::flow::replacePageHook(SCREEN_ID_LOKER_GO_PHONE, LV_SCR_LOAD_ANIM_NONE,
                               0, 0);
  }
}

void LockerAvailability::onPickupLockerClicked(lv_event_t *event) {
  const int index =
      static_cast<int>(reinterpret_cast<intptr_t>(lv_event_get_user_data(event)));
  if (index < 0 || index >= LOCKER_COUNT) {
    return;
  }
  eez::flow::setGlobalVariable(FLOW_GLOBAL_VARIABLE_LOKERGO_PIN_AMBIL,
                               eez::StringValue(""));
  eez::flow::setGlobalVariable(FLOW_GLOBAL_VARIABLE_LOKERGO_LOKER,
                               eez::StringValue(LOCKER_CODES[index]));
  if (eez::flow::replacePageHook != nullptr) {
    eez::flow::replacePageHook(SCREEN_ID_LOKER_GO_PICKUP_PIN,
                               LV_SCR_LOAD_ANIM_NONE, 0, 0);
  }
}
