#pragma once

#include <atomic>
#include <stdint.h>

class QrisPaymentFlow {
public:
  explicit QrisPaymentFlow(int32_t amount) : amount_(amount) {}

  void tick();

private:
  void captureConfirmedLocker();
  void startCharge();
  static void chargeTask(void *context);
  void charge() const;

  const int32_t amount_;
  bool wasOnConfirmScreen_ = false;
  char confirmedLocker_[4]{};
  std::atomic<bool> chargeInProgress_{false};
  char orderId_[48]{};
};
