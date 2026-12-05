#pragma once

#include <atomic>
#include <lvgl.h>
#include <stdint.h>

#include "MidtransQrisClient.h"

class BookingStorage;
class LockerAvailability;

class QrisPaymentFlow {
public:
  struct Config {
    int32_t amount = 5000;
    uint32_t inquiryIntervalMs = 3000;
    uint32_t inquiryTimeoutMs = 180000;
  };

  explicit QrisPaymentFlow(Config config);
  explicit QrisPaymentFlow(int32_t amount)
      : QrisPaymentFlow(Config{amount, 3000, 180000}) {}

  // Call once after ui_init() to intercept navigation to QRISPage.
  void begin(BookingStorage *bookingStorage = nullptr,
             LockerAvailability *lockerAvailability = nullptr);
  void tick();

  void setInquiryIntervalMs(uint32_t intervalMs);
  void setInquiryTimeoutMs(uint32_t timeoutMs);
  uint32_t inquiryIntervalMs() const { return config_.inquiryIntervalMs; }
  uint32_t inquiryTimeoutMs() const { return config_.inquiryTimeoutMs; }

  const MidtransQrisClient::Result &lastResult() const { return lastResult_; }
  const MidtransQrisClient::StatusResult &lastInquiryResult() const {
    return lastInquiryResult_;
  }

private:
  enum class State : uint8_t {
    Idle,
    Loading,
    Error,
    Polling,
  };

  enum class TaskOutcome : uint8_t {
    None,
    Running,
    Succeeded,
    Failed,
  };

  using ReplacePageFn = void (*)(int16_t pageId, uint32_t animType,
                                 uint32_t speed, uint32_t delay);

  static void replacePageInterceptor(int16_t pageId, uint32_t animType,
                                     uint32_t speed, uint32_t delay);
  static void chargeTask(void *context);
  static void inquiryTask(void *context);
  static void onRetryClicked(lv_event_t *event);
  static void onDismissClicked(lv_event_t *event);

  void handleReplacePage(int16_t pageId, uint32_t animType, uint32_t speed,
                         uint32_t delay);
  void captureConfirmedInputs();
  void restoreConfirmedInputs() const;
  void clearConfirmedInputs();
  void startCharge();
  void charge();
  void handleTaskCompletion();

  void startInquiry(const char *locker, const char *phone, const char *pin);
  void stopInquiry();
  void tickInquiry();
  void persistPaidBooking(const MidtransQrisClient::StatusResult &result);
  void updateAmountLabel(const char *locker) const;
  void updateCountdownLabel(uint32_t remainingSeconds);
  void launchInquiryTask();
  void runInquiry();
  void drainInquiryResult();
  void navigateToScreen(int16_t screenId, uint32_t animType = 0,
                        uint32_t speed = 0, uint32_t delay = 0);

  void showLoadingOverlay();
  void showErrorOverlay(const char *message);
  void hideOverlay();

  static QrisPaymentFlow *activeInstance_;
  static ReplacePageFn originalReplacePageHook_;

  Config config_;
  BookingStorage *bookingStorage_ = nullptr;
  LockerAvailability *lockerAvailability_ = nullptr;
  State state_ = State::Idle;
  std::atomic<TaskOutcome> taskOutcome_{TaskOutcome::None};
  bool retryRequested_ = false;
  bool dismissRequested_ = false;

  uint32_t pendingAnimType_ = 0;
  uint32_t pendingAnimSpeed_ = 0;
  uint32_t pendingAnimDelay_ = 0;

  char confirmedLocker_[4]{};
  char confirmedPhone_[24]{};
  char confirmedPin_[8]{};
  char orderId_[48]{};

  // Inquiry polling state.
  uint32_t inquirySessionId_ = 0;
  uint32_t taskInquirySessionId_ = 0;
  uint32_t inquiryStartedAtMs_ = 0;
  uint32_t lastInquiryAtMs_ = 0;
  uint32_t lastCountdownSeconds_ = UINT32_MAX;
  bool seenQrisScreen_ = false;
  char pollingInquiryUrl_[256]{};
  char pollingOrderId_[48]{};
  char pollingLocker_[4]{};
  char pollingPhone_[24]{};
  char pollingPin_[8]{};
  char activeInquiryUrl_[256]{};
  char activeOrderId_[48]{};
  std::atomic<bool> inquiryTaskRunning_{false};
  std::atomic<bool> inquiryResultReady_{false};

  MidtransQrisClient::Result lastResult_{};
  MidtransQrisClient::StatusResult taskInquiryResult_{};
  MidtransQrisClient::StatusResult lastInquiryResult_{};
  lv_obj_t *overlay_ = nullptr;
};
