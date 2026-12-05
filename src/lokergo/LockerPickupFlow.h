#pragma once

#include <lvgl.h>
#include <stdint.h>

class BookingStorage;
class LockerAvailability;

class LockerPickupFlow {
public:
  struct Config {
    uint32_t autoHomeTimeoutMs = 10000;
  };

  LockerPickupFlow() : LockerPickupFlow(Config{}) {}
  explicit LockerPickupFlow(Config config);

  // Call once after ui_init().
  void begin(BookingStorage *bookingStorage = nullptr,
             LockerAvailability *lockerAvailability = nullptr);
  void tick();

  void setAutoHomeTimeoutMs(uint32_t timeoutMs);
  uint32_t autoHomeTimeoutMs() const { return config_.autoHomeTimeoutMs; }

private:
  static void onUnlockClicked(lv_event_t *event);
  static void onDoorClosedClicked(lv_event_t *event);
  static void onEndRentalClicked(lv_event_t *event);
  static void onKeepRentalClicked(lv_event_t *event);
  static void onErrorDismissClicked(lv_event_t *event);

  // Method handler untuk membuka pintu loker saat pengambilan (sementara log).
  void openLockerForPickup(const char *lockerCode);

  void configurePickupPinScreen();
  void configurePickupDoorScreen();
  void configureEndRentalScreen();
  void configurePickupDoneScreen();

  void updateUnlockButtonState();
  void handleUnlockRequest();
  void handleDoorClosedRequest();
  void handleEndRentalRequest();
  void handleKeepRentalRequest();

  void startAutoHomeCountdown();
  void stopAutoHomeCountdown();
  void tickAutoHomeCountdown();
  void updateCountdownLabel(uint32_t remainingSeconds);

  void showPinErrorOverlay(const char *lockerCode);
  void hideErrorOverlay();
  void clearSessionVariables() const;
  void navigateToScreen(int16_t screenId);

  Config config_;
  BookingStorage *bookingStorage_ = nullptr;
  LockerAvailability *lockerAvailability_ = nullptr;

  bool unlockRequested_ = false;
  bool doorClosedRequested_ = false;
  bool endRentalRequested_ = false;
  bool keepRentalRequested_ = false;
  bool dismissErrorRequested_ = false;

  bool unlockButtonEnabled_ = false;
  bool autoHomeActive_ = false;
  bool seenPickupDoneScreen_ = false;
  uint32_t pickupDoneStartedAtMs_ = 0;
  uint32_t lastDisplayedSeconds_ = UINT32_MAX;

  lv_obj_t *unlockButton_ = nullptr;
  lv_obj_t *doorClosedButton_ = nullptr;
  lv_obj_t *endRentalButton_ = nullptr;
  lv_obj_t *keepRentalButton_ = nullptr;
  lv_obj_t *countdownLabel_ = nullptr;
  lv_obj_t *errorOverlay_ = nullptr;
};
