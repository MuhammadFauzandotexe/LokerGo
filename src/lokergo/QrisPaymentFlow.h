#pragma once

#include <atomic>
#include <lvgl.h>
#include <stdint.h>

#include "MidtransQrisClient.h"

class QrisPaymentFlow {
public:
  explicit QrisPaymentFlow(int32_t amount) : amount_(amount) {}

  // Call once after ui_init() to intercept navigation to QRISPage.
  void begin();
  void tick();

  const MidtransQrisClient::Result &lastResult() const { return lastResult_; }

private:
  enum class State : uint8_t {
    Idle,
    Loading,
    Error,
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
  void showLoadingOverlay();
  void showErrorOverlay(const char *message);
  void hideOverlay();

  static QrisPaymentFlow *activeInstance_;
  static ReplacePageFn originalReplacePageHook_;

  const int32_t amount_;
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

  MidtransQrisClient::Result lastResult_{};
  lv_obj_t *overlay_ = nullptr;
};
