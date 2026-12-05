#pragma once

#include <lvgl.h>
#include <stdint.h>

class BookingStorage;

class LockerAvailability {
public:
  static constexpr uint8_t LOCKER_COUNT = 4;

  // Call once after ui_init() to replace static EEZ Studio mocks with real state.
  void begin(const BookingStorage *storage = nullptr);
  void syncFromStorage();

  void setOccupied(uint8_t index, bool occupied);
  bool isOccupied(uint8_t index) const;
  uint8_t availableCount() const;

private:
  struct LockerCard {
    lv_obj_t *button = nullptr;
    lv_obj_t *codeLabel = nullptr;
    lv_obj_t *statusLabel = nullptr;
  };

  static void onDepositLockerClicked(lv_event_t *event);
  static void onPickupLockerClicked(lv_event_t *event);

  void discoverDepositCards();
  void discoverPickupCards();
  void discoverBerandaSummary();
  void syncUi();
  void applyDepositCardState(uint8_t index);
  void applyPickupCardState(uint8_t index);
  void updateBerandaSummary();

  const BookingStorage *storage_ = nullptr;
  bool occupied_[LOCKER_COUNT]{false, false, false, false};
  LockerCard depositCards_[LOCKER_COUNT]{};
  LockerCard pickupCards_[LOCKER_COUNT]{};
  lv_obj_t *berandaSummaryLabel_ = nullptr;
};
