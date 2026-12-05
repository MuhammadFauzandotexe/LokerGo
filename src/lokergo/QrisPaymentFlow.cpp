#include "QrisPaymentFlow.h"

#include <Arduino.h>
#include <WiFi.h>
#include <cstring>
#include <esp_random.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <time.h>

#include "MidtransQrisClient.h"
#include "ui/eez-flow.h"
#include "ui/screens.h"
#include "ui/vars.h"

namespace {

constexpr uint32_t CHARGE_TASK_STACK_BYTES = 12288;
constexpr time_t MIN_VALID_UNIX_TIME = 1704067200; // 2024-01-01 UTC

const char *flowText(const eez::Value &value) {
  const char *text = value.getString();
  return text ? text : "";
}

void logPaymentError(const char *orderId,
                     const MidtransQrisClient::Result &result) {
  Serial.printf("[QRIS] Request gagal order=%s http=%d transport=%d pesan=%s\n",
                orderId, result.httpStatus, result.transportCode,
                result.errorMessage.c_str());
}

} // namespace

void QrisPaymentFlow::tick() {
  const lv_obj_t *screen = lv_scr_act();
  if (screen == objects.loker_go_confirm_pin) {
    wasOnConfirmScreen_ = true;
    captureConfirmedLocker();
    return;
  }

  if (wasOnConfirmScreen_ && screen == objects.qris_page &&
      confirmedLocker_[0] != '\0') {
    startCharge();
  }
  wasOnConfirmScreen_ = false;
  confirmedLocker_[0] = '\0';
}

void QrisPaymentFlow::captureConfirmedLocker() {
  using eez::flow::getGlobalVariable;
  const auto pinValue = getGlobalVariable(FLOW_GLOBAL_VARIABLE_LOKERGO_PIN_BARU);
  const auto confirmationValue =
      getGlobalVariable(FLOW_GLOBAL_VARIABLE_LOKERGO_PIN_ULANG);
  const char *pin = flowText(pinValue);
  const char *confirmation = flowText(confirmationValue);

  // Submit clears both values before EEZ runs its screen change.
  if (*pin == '\0' && *confirmation == '\0') {
    return;
  }

  confirmedLocker_[0] = '\0';
  if (std::strlen(pin) != 6 || std::strspn(pin, "0123456789") != 6 ||
      std::strcmp(pin, confirmation) != 0) {
    return;
  }

  const auto lockerValue = getGlobalVariable(FLOW_GLOBAL_VARIABLE_LOKERGO_LOKER);
  const char *locker = flowText(lockerValue);
  if (std::strlen(locker) == 3 && locker[0] == 'L' &&
      std::strspn(locker + 1, "0123456789") == 2) {
    std::memcpy(confirmedLocker_, locker, sizeof(confirmedLocker_));
  }
}

void QrisPaymentFlow::startCharge() {
  if (chargeInProgress_.exchange(true)) {
    Serial.println("[QRIS] Charge masih berjalan");
    return;
  }

  const auto randomHigh = static_cast<unsigned long>(esp_random());
  const auto randomLow = static_cast<unsigned long>(esp_random());
  snprintf(orderId_, sizeof(orderId_), "LKG-%s-%012llx-%08lx%08lx",
           confirmedLocker_, static_cast<unsigned long long>(ESP.getEfuseMac()),
           randomHigh, randomLow);

  if (xTaskCreate(chargeTask, "qris_charge", CHARGE_TASK_STACK_BYTES, this, 1,
                  nullptr) != pdPASS) {
    Serial.println("[QRIS] Gagal memulai task charge");
    chargeInProgress_ = false;
  }
}

void QrisPaymentFlow::chargeTask(void *context) {
  auto &flow = *static_cast<QrisPaymentFlow *>(context);
  flow.charge();
  flow.chargeInProgress_ = false;
  vTaskDelete(nullptr);
}

void QrisPaymentFlow::charge() const {
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("[QRIS] Request belum dikirim, Wi-Fi belum terhubung");
    return;
  }
  if (time(nullptr) < MIN_VALID_UNIX_TIME) {
    Serial.println("[QRIS] Request belum dikirim, jam perangkat belum siap untuk TLS");
    return;
  }

  const MidtransQrisClient client;
  Serial.printf("[QRIS] Request QRIS order=%s nominal=%ld\n", orderId_,
                static_cast<long>(amount_));
  const auto result = client.createQris(orderId_, amount_);
  if (!result.ok()) {
    logPaymentError(orderId_, result);
    return;
  }

  Serial.printf("[QRIS] QRIS berhasil order=%s http=%d token=%s expiry=%s\n",
                result.orderId.c_str(), result.httpStatus,
                result.token.c_str(), result.expiryTime.c_str());
  Serial.printf("[QRIS] inquiry_url=%s\n", result.inquiryUrl.c_str());
  Serial.printf("[QRIS] qris_url=%s\n", result.qrisUrl.c_str());
  Serial.printf("[QRIS] redirect_url=%s\n", result.redirectUrl.c_str());
  Serial.printf("[QRIS] qr_string=%s\n", result.qrString.c_str());
}
