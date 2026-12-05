#pragma once

#include <lvgl.h>
#include <stdint.h>

class BookingStorage;

class LockerOpenFlow {
public:
  struct Config {
    uint32_t autoHomeTimeoutMs = 10000;
  };

  LockerOpenFlow() : LockerOpenFlow(Config{}) {}
  explicit LockerOpenFlow(Config config);

  // Call once after ui_init().
  void begin(BookingStorage *bookingStorage = nullptr);
  void tick();

  void setAutoHomeTimeoutMs(uint32_t timeoutMs);
  uint32_t autoHomeTimeoutMs() const { return config_.autoHomeTimeoutMs; }

private:
  static void onOpenLockerClicked(lv_event_t *event);

  // Method handler untuk membuka pintu loker (sementara hanya log).
  void openLocker(const char *lockerCode);

  void configureOpenLockerScreen();
  void configureDepositDoneScreen();
  void handleOpenLockerRequest();
  void startAutoHomeCountdown();
  void stopAutoHomeCountdown();
  void tickAutoHomeCountdown();
  void updateCountdownLabel(uint32_t remainingSeconds);
  void navigateToHome();

  Config config_;
  BookingStorage *bookingStorage_ = nullptr;
  bool openLockerRequested_ = false;
  bool autoHomeActive_ = false;
  bool seenDepositDoneScreen_ = false;
  uint32_t depositDoneStartedAtMs_ = 0;
  uint32_t lastDisplayedSeconds_ = UINT32_MAX;

  lv_obj_t *openLockerButton_ = nullptr;
  lv_obj_t *countdownLabel_ = nullptr;
};
