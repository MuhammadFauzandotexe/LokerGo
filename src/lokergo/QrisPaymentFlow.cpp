#include "QrisPaymentFlow.h"

#include <Arduino.h>
#include <WiFi.h>
#include <cstring>
#include <esp_random.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <time.h>

#include "BookingStorage.h"
#include "LockerAvailability.h"
#include "ui/eez-flow.h"
#include "ui/fonts.h"
#include "ui/screens.h"
#include "ui/vars.h"

QrisPaymentFlow *QrisPaymentFlow::activeInstance_ = nullptr;
QrisPaymentFlow::ReplacePageFn QrisPaymentFlow::originalReplacePageHook_ =
    nullptr;

namespace {

constexpr uint32_t CHARGE_TASK_STACK_BYTES = 12288;
constexpr uint32_t INQUIRY_TASK_STACK_BYTES = 12288;
constexpr uint32_t MIN_INQUIRY_INTERVAL_MS = 1000;
constexpr uint32_t MIN_INQUIRY_TIMEOUT_MS = 5000;
constexpr time_t MIN_VALID_UNIX_TIME = 1704067200; // 2024-01-01 UTC
constexpr lv_style_selector_t MAIN_PRESSED =
    static_cast<lv_style_selector_t>(LV_PART_MAIN) |
    static_cast<lv_style_selector_t>(LV_STATE_PRESSED);

const char *flowText(const eez::Value &value) {
  const char *text = value.getString();
  return text ? text : "";
}

void copyText(char *dst, size_t dstSize, const char *src) {
  if (dstSize == 0) {
    return;
  }
  snprintf(dst, dstSize, "%s", src ? src : "");
}

bool isValidLocker(const char *locker) {
  return locker && std::strlen(locker) == 3 && locker[0] == 'L' &&
         std::strspn(locker + 1, "0123456789") == 2;
}

String formatRupiah(int32_t amount) {
  const uint32_t value = amount > 0 ? static_cast<uint32_t>(amount) : 0;
  const String digits = String(value);
  const int len = digits.length();
  String formatted;
  formatted.reserve(len + len / 3 + 3);
  formatted += "Rp ";
  for (int i = 0; i < len; ++i) {
    formatted += digits[i];
    if ((len - i - 1) % 3 == 0 && i != len - 1) {
      formatted += '.';
    }
  }
  return formatted;
}

void logPaymentError(const char *orderId,
                     const MidtransQrisClient::Result &result) {
  Serial.printf("[QRIS] Request gagal order=%s http=%d transport=%d pesan=%s\n",
                orderId, result.httpStatus, result.transportCode,
                result.errorMessage.c_str());
}

const char *friendlyErrorMessage(const MidtransQrisClient::Result &result) {
  if (result.error == MidtransQrisClient::Error::Transport) {
    if (result.transportCode == 0 && !result.errorMessage.isEmpty()) {
      return result.errorMessage.c_str();
    }
    return "Koneksi ke server gagal. Periksa Wi-Fi lalu coba lagi.";
  }
  if (result.error == MidtransQrisClient::Error::Http) {
    return "Server pembayaran sedang bermasalah. Coba beberapa saat lagi.";
  }
  if (!result.errorMessage.isEmpty()) {
    return result.errorMessage.c_str();
  }
  return "Gagal membuat kode QRIS. Silakan coba lagi.";
}

lv_obj_t *createModalCard(lv_obj_t *overlay) {
  lv_obj_t *card = lv_obj_create(overlay);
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
  return card;
}

} // namespace

QrisPaymentFlow::QrisPaymentFlow(Config config) : config_(config) {
  setInquiryIntervalMs(config.inquiryIntervalMs);
  setInquiryTimeoutMs(config.inquiryTimeoutMs);
}

void QrisPaymentFlow::setInquiryIntervalMs(uint32_t intervalMs) {
  config_.inquiryIntervalMs =
      intervalMs < MIN_INQUIRY_INTERVAL_MS ? MIN_INQUIRY_INTERVAL_MS : intervalMs;
}

void QrisPaymentFlow::setInquiryTimeoutMs(uint32_t timeoutMs) {
  config_.inquiryTimeoutMs =
      timeoutMs < MIN_INQUIRY_TIMEOUT_MS ? MIN_INQUIRY_TIMEOUT_MS : timeoutMs;
}

void QrisPaymentFlow::begin(BookingStorage *bookingStorage,
                            LockerAvailability *lockerAvailability) {
  bookingStorage_ = bookingStorage;
  lockerAvailability_ = lockerAvailability;
  activeInstance_ = this;
  if (originalReplacePageHook_ == nullptr &&
      eez::flow::replacePageHook != replacePageInterceptor) {
    originalReplacePageHook_ = eez::flow::replacePageHook;
    eez::flow::replacePageHook = replacePageInterceptor;
  }
}

void QrisPaymentFlow::replacePageInterceptor(int16_t pageId, uint32_t animType,
                                             uint32_t speed, uint32_t delay) {
  if (activeInstance_ != nullptr) {
    activeInstance_->handleReplacePage(pageId, animType, speed, delay);
    return;
  }
  if (originalReplacePageHook_ != nullptr) {
    originalReplacePageHook_(pageId, animType, speed, delay);
  }
}

void QrisPaymentFlow::handleReplacePage(int16_t pageId, uint32_t animType,
                                        uint32_t speed, uint32_t delay) {
  if (state_ == State::Loading) {
    return;
  }

  if (state_ == State::Polling && pageId != SCREEN_ID_QRIS_PAGE) {
    Serial.println("[QRIS] Inquiry dihentikan karena keluar dari halaman QRIS");
    stopInquiry();
  }

  if (pageId == SCREEN_ID_QRIS_PAGE &&
      lv_scr_act() == objects.loker_go_confirm_pin) {
    if (confirmedLocker_[0] == '\0') {
      const auto lockerValue =
          eez::flow::getGlobalVariable(FLOW_GLOBAL_VARIABLE_LOKERGO_LOKER);
      const char *locker = flowText(lockerValue);
      if (isValidLocker(locker)) {
        copyText(confirmedLocker_, sizeof(confirmedLocker_), locker);
      }
    }

    if (confirmedLocker_[0] != '\0') {
      pendingAnimType_ = animType;
      pendingAnimSpeed_ = speed;
      pendingAnimDelay_ = delay;
      startCharge();
      return;
    }
  }

  navigateToScreen(pageId, animType, speed, delay);
}

void QrisPaymentFlow::tick() {
  drainInquiryResult();

  if (state_ == State::Loading) {
    handleTaskCompletion();
    return;
  }

  if (state_ == State::Error) {
    if (retryRequested_) {
      retryRequested_ = false;
      startCharge();
      return;
    }
    if (dismissRequested_) {
      dismissRequested_ = false;
      hideOverlay();
      state_ = State::Idle;
      return;
    }
    return;
  }

  if (state_ == State::Polling) {
    tickInquiry();
    return;
  }

  if (lv_scr_act() == objects.loker_go_confirm_pin) {
    captureConfirmedInputs();
  } else {
    clearConfirmedInputs();
  }
}

void QrisPaymentFlow::captureConfirmedInputs() {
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

  clearConfirmedInputs();
  if (std::strlen(pin) != 6 || std::strspn(pin, "0123456789") != 6 ||
      std::strcmp(pin, confirmation) != 0) {
    return;
  }

  const auto lockerValue = getGlobalVariable(FLOW_GLOBAL_VARIABLE_LOKERGO_LOKER);
  const char *locker = flowText(lockerValue);
  if (!isValidLocker(locker)) {
    return;
  }

  const auto phoneValue = getGlobalVariable(FLOW_GLOBAL_VARIABLE_LOKERGO_HP);
  copyText(confirmedLocker_, sizeof(confirmedLocker_), locker);
  copyText(confirmedPhone_, sizeof(confirmedPhone_), flowText(phoneValue));
  copyText(confirmedPin_, sizeof(confirmedPin_), pin);
}

void QrisPaymentFlow::restoreConfirmedInputs() const {
  if (confirmedPhone_[0] != '\0') {
    eez::flow::setGlobalVariable(FLOW_GLOBAL_VARIABLE_LOKERGO_HP,
                                 eez::StringValue(confirmedPhone_));
  }
  if (confirmedPin_[0] != '\0') {
    eez::flow::setGlobalVariable(FLOW_GLOBAL_VARIABLE_LOKERGO_PIN_BARU,
                                 eez::StringValue(confirmedPin_));
    eez::flow::setGlobalVariable(FLOW_GLOBAL_VARIABLE_LOKERGO_PIN_ULANG,
                                 eez::StringValue(confirmedPin_));
  }
}

void QrisPaymentFlow::clearConfirmedInputs() {
  confirmedLocker_[0] = '\0';
  confirmedPhone_[0] = '\0';
  confirmedPin_[0] = '\0';
}

void QrisPaymentFlow::startCharge() {
  if (taskOutcome_.load(std::memory_order_acquire) == TaskOutcome::Running) {
    Serial.println("[QRIS] Request masih berjalan");
    return;
  }

  stopInquiry();

  const auto randomHigh = static_cast<unsigned long>(esp_random());
  const auto randomLow = static_cast<unsigned long>(esp_random());
  snprintf(orderId_, sizeof(orderId_), "LKG-%s-%012llx-%08lx%08lx",
           confirmedLocker_, static_cast<unsigned long long>(ESP.getEfuseMac()),
           randomHigh, randomLow);

  lastResult_ = MidtransQrisClient::Result{};
  state_ = State::Loading;
  retryRequested_ = false;
  dismissRequested_ = false;
  showLoadingOverlay();
  taskOutcome_.store(TaskOutcome::Running, std::memory_order_release);

  if (xTaskCreate(chargeTask, "qris_charge", CHARGE_TASK_STACK_BYTES, this, 1,
                  nullptr) != pdPASS) {
    Serial.println("[QRIS] Gagal memulai task QRIS");
    taskOutcome_.store(TaskOutcome::None, std::memory_order_release);
    restoreConfirmedInputs();
    state_ = State::Error;
    showErrorOverlay("Gagal memulai proses pembayaran.");
  }
}

void QrisPaymentFlow::chargeTask(void *context) {
  auto &flow = *static_cast<QrisPaymentFlow *>(context);
  flow.charge();
  vTaskDelete(nullptr);
}

void QrisPaymentFlow::charge() {
  MidtransQrisClient::Result result;
  result.orderId = orderId_;

  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("[QRIS] Request belum dikirim, Wi-Fi belum terhubung");
    result.error = MidtransQrisClient::Error::Transport;
    result.errorMessage = "Wi-Fi belum terhubung";
    lastResult_ = result;
    taskOutcome_.store(TaskOutcome::Failed, std::memory_order_release);
    return;
  }
  if (time(nullptr) < MIN_VALID_UNIX_TIME) {
    Serial.println("[QRIS] Request belum dikirim, jam perangkat belum siap untuk TLS");
    result.error = MidtransQrisClient::Error::InvalidInput;
    result.errorMessage = "Jam perangkat belum tersinkron, coba lagi sebentar";
    lastResult_ = result;
    taskOutcome_.store(TaskOutcome::Failed, std::memory_order_release);
    return;
  }

  const MidtransQrisClient client;
  Serial.printf("[QRIS] Request QRIS order=%s nominal=%ld\n", orderId_,
                static_cast<long>(config_.amount));
  result = client.createQris(orderId_, config_.amount);
  lastResult_ = result;

  if (!result.ok()) {
    logPaymentError(orderId_, result);
    taskOutcome_.store(TaskOutcome::Failed, std::memory_order_release);
    return;
  }

  Serial.printf("[QRIS] QRIS berhasil order=%s http=%d token=%s expiry=%s\n",
                result.orderId.c_str(), result.httpStatus,
                result.token.c_str(), result.expiryTime.c_str());
  Serial.printf("[QRIS] inquiry_url=%s\n", result.inquiryUrl.c_str());
  Serial.printf("[QRIS] qris_url=%s\n", result.qrisUrl.c_str());
  Serial.printf("[QRIS] redirect_url=%s\n", result.redirectUrl.c_str());
  Serial.printf("[QRIS] qr_string=%s\n", result.qrString.c_str());
  taskOutcome_.store(TaskOutcome::Succeeded, std::memory_order_release);
}

void QrisPaymentFlow::handleTaskCompletion() {
  const TaskOutcome outcome = taskOutcome_.load(std::memory_order_acquire);
  if (outcome != TaskOutcome::Succeeded && outcome != TaskOutcome::Failed) {
    return;
  }
  taskOutcome_.store(TaskOutcome::None, std::memory_order_release);

  if (outcome == TaskOutcome::Succeeded) {
    if (objects.qris_placeholder == nullptr || lastResult_.qrString.isEmpty() ||
        lv_qrcode_update(objects.qris_placeholder, lastResult_.qrString.c_str(),
                         lastResult_.qrString.length()) != LV_RES_OK) {
      Serial.println("[QRIS] Gagal update qris_placeholder dengan qr_string");
      restoreConfirmedInputs();
      state_ = State::Error;
      showErrorOverlay("Gagal menampilkan kode QRIS. Silakan coba lagi.");
      return;
    }

    hideOverlay();
    char bookedLocker[sizeof(confirmedLocker_)];
    char bookedPhone[sizeof(confirmedPhone_)];
    char bookedPin[sizeof(confirmedPin_)];
    copyText(bookedLocker, sizeof(bookedLocker), confirmedLocker_);
    copyText(bookedPhone, sizeof(bookedPhone), confirmedPhone_);
    copyText(bookedPin, sizeof(bookedPin), confirmedPin_);

    updateAmountLabel(bookedLocker);
    clearConfirmedInputs();
    eez::flow::setGlobalVariable(FLOW_GLOBAL_VARIABLE_LOKERGO_HP,
                                 eez::StringValue(""));
    eez::flow::setGlobalVariable(FLOW_GLOBAL_VARIABLE_LOKERGO_PIN_BARU,
                                 eez::StringValue(""));
    eez::flow::setGlobalVariable(FLOW_GLOBAL_VARIABLE_LOKERGO_PIN_ULANG,
                                 eez::StringValue(""));
    lastCountdownSeconds_ = UINT32_MAX;
    updateCountdownLabel((config_.inquiryTimeoutMs + 999UL) / 1000UL);
    navigateToScreen(SCREEN_ID_QRIS_PAGE, pendingAnimType_, pendingAnimSpeed_,
                     pendingAnimDelay_);
    startInquiry(bookedLocker, bookedPhone, bookedPin);
    return;
  }

  restoreConfirmedInputs();
  state_ = State::Error;
  showErrorOverlay(friendlyErrorMessage(lastResult_));
}

void QrisPaymentFlow::startInquiry(const char *locker, const char *phone,
                                   const char *pin) {
  ++inquirySessionId_;
  pollingInquiryUrl_[0] = '\0';
  pollingOrderId_[0] = '\0';
  pollingLocker_[0] = '\0';
  pollingPhone_[0] = '\0';
  pollingPin_[0] = '\0';
  lastInquiryResult_ = MidtransQrisClient::StatusResult{};

  if (lastResult_.inquiryUrl.isEmpty()) {
    Serial.println("[QRIS] inquiry_url kosong, inquiry tidak dimulai");
    state_ = State::Idle;
    return;
  }

  copyText(pollingInquiryUrl_, sizeof(pollingInquiryUrl_),
           lastResult_.inquiryUrl.c_str());
  copyText(pollingOrderId_, sizeof(pollingOrderId_),
           lastResult_.orderId.c_str());
  copyText(pollingLocker_, sizeof(pollingLocker_), locker);
  copyText(pollingPhone_, sizeof(pollingPhone_), phone);
  copyText(pollingPin_, sizeof(pollingPin_), pin);

  const uint32_t now = millis();
  inquiryStartedAtMs_ = now;
  lastInquiryAtMs_ = now;
  seenQrisScreen_ = (lv_scr_act() == objects.qris_page);
  state_ = State::Polling;

  Serial.printf("[QRIS] Mulai inquiry order=%s interval=%lu ms timeout=%lu ms\n",
                pollingOrderId_,
                static_cast<unsigned long>(config_.inquiryIntervalMs),
                static_cast<unsigned long>(config_.inquiryTimeoutMs));
}

void QrisPaymentFlow::stopInquiry() {
  ++inquirySessionId_;
  pollingInquiryUrl_[0] = '\0';
  pollingOrderId_[0] = '\0';
  pollingLocker_[0] = '\0';
  pollingPhone_[0] = '\0';
  pollingPin_[0] = '\0';
  seenQrisScreen_ = false;
  if (state_ == State::Polling) {
    state_ = State::Idle;
  }
}

void QrisPaymentFlow::tickInquiry() {
  if (lv_scr_act() == objects.qris_page) {
    seenQrisScreen_ = true;
  } else if (seenQrisScreen_) {
    Serial.println("[QRIS] Inquiry dihentikan, layar aktif bukan QRISPage");
    stopInquiry();
    return;
  }

  const uint32_t now = millis();
  const uint32_t elapsedMs = now - inquiryStartedAtMs_;
  const uint32_t remainingMs =
      elapsedMs >= config_.inquiryTimeoutMs ? 0
                                            : (config_.inquiryTimeoutMs - elapsedMs);
  updateCountdownLabel((remainingMs + 999UL) / 1000UL);

  if (elapsedMs >= config_.inquiryTimeoutMs) {
    Serial.printf("[QRIS] Inquiry timeout (%lu ms) order=%s, buka halaman gagal\n",
                  static_cast<unsigned long>(elapsedMs), pollingOrderId_);
    stopInquiry();
    navigateToScreen(SCREEN_ID_LOKER_GO_QRIS_EXPIRED);
    return;
  }

  if (inquiryTaskRunning_.load(std::memory_order_acquire) ||
      inquiryResultReady_.load(std::memory_order_acquire)) {
    return;
  }

  if (now - lastInquiryAtMs_ >= config_.inquiryIntervalMs) {
    lastInquiryAtMs_ = now;
    launchInquiryTask();
  }
}

void QrisPaymentFlow::updateAmountLabel(const char *locker) const {
  if (objects.qris_amount_placeholder == nullptr) {
    return;
  }
  const String formattedAmount = formatRupiah(config_.amount);
  String text;
  if (locker != nullptr && *locker != '\0') {
    text = String(locker) + " - " + formattedAmount;
  } else {
    text = formattedAmount;
  }
  lv_label_set_text(objects.qris_amount_placeholder, text.c_str());
}

void QrisPaymentFlow::updateCountdownLabel(uint32_t remainingSeconds) {
  if (objects.qris_counter_down_placeholder == nullptr ||
      remainingSeconds == lastCountdownSeconds_) {
    return;
  }
  lastCountdownSeconds_ = remainingSeconds;
  const uint32_t minutes = remainingSeconds / 60UL;
  const uint32_t seconds = remainingSeconds % 60UL;
  char text[12];
  snprintf(text, sizeof(text), "%02lu:%02lu", static_cast<unsigned long>(minutes),
           static_cast<unsigned long>(seconds));
  lv_label_set_text(objects.qris_counter_down_placeholder, text);
}

void QrisPaymentFlow::launchInquiryTask() {
  if (pollingInquiryUrl_[0] == '\0') {
    return;
  }

  copyText(activeInquiryUrl_, sizeof(activeInquiryUrl_), pollingInquiryUrl_);
  copyText(activeOrderId_, sizeof(activeOrderId_), pollingOrderId_);
  taskInquirySessionId_ = inquirySessionId_;
  inquiryTaskRunning_.store(true, std::memory_order_release);

  if (xTaskCreate(inquiryTask, "qris_inquiry", INQUIRY_TASK_STACK_BYTES, this,
                  1, nullptr) != pdPASS) {
    Serial.println("[QRIS] Gagal memulai task inquiry");
    inquiryTaskRunning_.store(false, std::memory_order_release);
  }
}

void QrisPaymentFlow::inquiryTask(void *context) {
  auto &flow = *static_cast<QrisPaymentFlow *>(context);
  flow.runInquiry();
  vTaskDelete(nullptr);
}

void QrisPaymentFlow::runInquiry() {
  MidtransQrisClient::StatusResult result;
  result.orderId = activeOrderId_;

  if (WiFi.status() != WL_CONNECTED) {
    result.error = MidtransQrisClient::Error::Transport;
    result.errorMessage = "Wi-Fi belum terhubung";
  } else {
    const MidtransQrisClient client;
    result = client.checkTransactionStatus(activeInquiryUrl_);
  }

  taskInquiryResult_ = result;
  inquiryResultReady_.store(true, std::memory_order_release);
  inquiryTaskRunning_.store(false, std::memory_order_release);
}

void QrisPaymentFlow::drainInquiryResult() {
  if (!inquiryResultReady_.load(std::memory_order_acquire) ||
      inquiryTaskRunning_.load(std::memory_order_acquire)) {
    return;
  }

  const MidtransQrisClient::StatusResult result = taskInquiryResult_;
  const uint32_t resultSessionId = taskInquirySessionId_;
  inquiryResultReady_.store(false, std::memory_order_release);

  if (state_ != State::Polling || resultSessionId != inquirySessionId_) {
    return;
  }

  lastInquiryResult_ = result;
  if (!result.ok()) {
    Serial.printf("[QRIS] Inquiry gagal order=%s http=%d transport=%d pesan=%s\n",
                  pollingOrderId_, result.httpStatus, result.transportCode,
                  result.errorMessage.c_str());
    return;
  }

  Serial.printf("[QRIS] Inquiry order=%s http=%d status=%s fraud=%s\n",
                pollingOrderId_, result.httpStatus,
                result.transactionStatus.c_str(), result.fraudStatus.c_str());

  if (result.isPaid()) {
    Serial.printf("[QRIS] Pembayaran berhasil order=%s transaksi=%s\n",
                  pollingOrderId_, result.transactionId.c_str());
    persistPaidBooking(result);
    stopInquiry();
    navigateToScreen(SCREEN_ID_PAYMENT_SUCCESS_PAGE);
    return;
  }

  if (result.isTerminalFailure()) {
    Serial.printf("[QRIS] Pembayaran gagal/kedaluwarsa order=%s status=%s\n",
                  pollingOrderId_, result.transactionStatus.c_str());
    stopInquiry();
    navigateToScreen(SCREEN_ID_LOKER_GO_QRIS_EXPIRED);
  }
}

void QrisPaymentFlow::persistPaidBooking(
    const MidtransQrisClient::StatusResult &result) {
  if (bookingStorage_ == nullptr) {
    return;
  }

  BookingStorage::BookingRecord record{};
  record.active = true;
  record.opened = false;
  copyText(record.lockerCode, sizeof(record.lockerCode), pollingLocker_);
  copyText(record.phone, sizeof(record.phone), pollingPhone_);
  copyText(record.pin, sizeof(record.pin), pollingPin_);
  copyText(record.orderId, sizeof(record.orderId), pollingOrderId_);
  copyText(record.transactionId, sizeof(record.transactionId),
           result.transactionId.c_str());
  record.amount = config_.amount;
  record.paidAtEpoch = static_cast<int64_t>(time(nullptr));

  if (bookingStorage_->saveBooking(record) && lockerAvailability_ != nullptr) {
    lockerAvailability_->syncFromStorage();
  }
}

void QrisPaymentFlow::navigateToScreen(int16_t screenId, uint32_t animType,
                                       uint32_t speed, uint32_t delay) {
  if (originalReplacePageHook_ != nullptr) {
    originalReplacePageHook_(screenId, animType, speed, delay);
  }
}

void QrisPaymentFlow::showLoadingOverlay() {
  hideOverlay();

  overlay_ = lv_obj_create(lv_layer_top());
  lv_obj_set_size(overlay_, LV_PCT(100), LV_PCT(100));
  lv_obj_set_pos(overlay_, 0, 0);
  lv_obj_add_flag(overlay_, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_clear_flag(overlay_, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_bg_color(overlay_, lv_color_hex(0x152534), 0);
  lv_obj_set_style_bg_opa(overlay_, 140, 0);
  lv_obj_set_style_border_width(overlay_, 0, 0);
  lv_obj_set_style_radius(overlay_, 0, 0);
  lv_obj_set_style_pad_all(overlay_, 0, 0);

  lv_obj_t *card = createModalCard(overlay_);

  lv_obj_t *spinner = lv_spinner_create(card, 1000, 60);
  lv_obj_set_size(spinner, 52, 52);
  lv_obj_set_style_arc_width(spinner, 6, LV_PART_MAIN);
  lv_obj_set_style_arc_width(spinner, 6, LV_PART_INDICATOR);
  lv_obj_set_style_arc_color(spinner, lv_color_hex(0xdcecf6), LV_PART_MAIN);
  lv_obj_set_style_arc_color(spinner, lv_color_hex(0x15658f),
                             LV_PART_INDICATOR);

  lv_obj_t *title = lv_label_create(card);
  lv_label_set_text_static(title, "Membuat QRIS...");
  lv_obj_set_style_text_font(title, &ui_font_inter18_bold, 0);
  lv_obj_set_style_text_color(title, lv_color_hex(0x152534), 0);
  lv_obj_set_style_text_align(title, LV_TEXT_ALIGN_CENTER, 0);

  lv_obj_t *subtitle = lv_label_create(card);
  lv_label_set_text_static(subtitle, "Mohon tunggu sebentar");
  lv_obj_set_style_text_font(subtitle, &lv_font_montserrat_12, 0);
  lv_obj_set_style_text_color(subtitle, lv_color_hex(0x415970), 0);
  lv_obj_set_style_text_align(subtitle, LV_TEXT_ALIGN_CENTER, 0);
}

void QrisPaymentFlow::showErrorOverlay(const char *message) {
  hideOverlay();

  overlay_ = lv_obj_create(lv_layer_top());
  lv_obj_set_size(overlay_, LV_PCT(100), LV_PCT(100));
  lv_obj_set_pos(overlay_, 0, 0);
  lv_obj_add_flag(overlay_, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_clear_flag(overlay_, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_bg_color(overlay_, lv_color_hex(0x152534), 0);
  lv_obj_set_style_bg_opa(overlay_, 140, 0);
  lv_obj_set_style_border_width(overlay_, 0, 0);
  lv_obj_set_style_radius(overlay_, 0, 0);
  lv_obj_set_style_pad_all(overlay_, 0, 0);

  lv_obj_t *card = createModalCard(overlay_);

  lv_obj_t *title = lv_label_create(card);
  lv_label_set_text_static(title, "Gagal Membuat QRIS");
  lv_obj_set_width(title, 188);
  lv_label_set_long_mode(title, LV_LABEL_LONG_WRAP);
  lv_obj_set_style_text_font(title, &ui_font_inter18_bold, 0);
  lv_obj_set_style_text_color(title, lv_color_hex(0xc62828), 0);
  lv_obj_set_style_text_align(title, LV_TEXT_ALIGN_CENTER, 0);

  lv_obj_t *desc = lv_label_create(card);
  lv_label_set_text(desc, message ? message : "Terjadi kesalahan.");
  lv_obj_set_width(desc, 188);
  lv_label_set_long_mode(desc, LV_LABEL_LONG_WRAP);
  lv_obj_set_style_text_font(desc, &lv_font_montserrat_12, 0);
  lv_obj_set_style_text_color(desc, lv_color_hex(0x415970), 0);
  lv_obj_set_style_text_align(desc, LV_TEXT_ALIGN_CENTER, 0);

  lv_obj_t *actions = lv_obj_create(card);
  lv_obj_set_size(actions, 188, LV_SIZE_CONTENT);
  lv_obj_clear_flag(actions, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_bg_opa(actions, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(actions, 0, 0);
  lv_obj_set_style_pad_all(actions, 0, 0);
  lv_obj_set_style_pad_column(actions, 8, 0);
  lv_obj_set_flex_flow(actions, LV_FLEX_FLOW_ROW);

  lv_obj_t *dismissBtn = lv_btn_create(actions);
  lv_obj_set_height(dismissBtn, 40);
  lv_obj_set_flex_grow(dismissBtn, 1);
  lv_obj_set_style_bg_color(dismissBtn, lv_color_hex(0xffffff), 0);
  lv_obj_set_style_bg_color(dismissBtn, lv_color_hex(0xdcecf6), MAIN_PRESSED);
  lv_obj_set_style_border_width(dismissBtn, 1, 0);
  lv_obj_set_style_border_color(dismissBtn, lv_color_hex(0xcedfeb), 0);
  lv_obj_set_style_radius(dismissBtn, 10, 0);
  lv_obj_set_style_shadow_width(dismissBtn, 0, 0);
  lv_obj_add_event_cb(dismissBtn, onDismissClicked, LV_EVENT_CLICKED, this);

  lv_obj_t *dismissLabel = lv_label_create(dismissBtn);
  lv_label_set_text_static(dismissLabel, "Tutup");
  lv_obj_set_style_text_font(dismissLabel, &lv_font_montserrat_14, 0);
  lv_obj_set_style_text_color(dismissLabel, lv_color_hex(0x152534), 0);
  lv_obj_center(dismissLabel);

  lv_obj_t *retryBtn = lv_btn_create(actions);
  lv_obj_set_height(retryBtn, 40);
  lv_obj_set_flex_grow(retryBtn, 1);
  lv_obj_set_style_bg_color(retryBtn, lv_color_hex(0x15658f), 0);
  lv_obj_set_style_bg_color(retryBtn, lv_color_hex(0x114f71), MAIN_PRESSED);
  lv_obj_set_style_border_width(retryBtn, 0, 0);
  lv_obj_set_style_radius(retryBtn, 10, 0);
  lv_obj_set_style_shadow_width(retryBtn, 0, 0);
  lv_obj_add_event_cb(retryBtn, onRetryClicked, LV_EVENT_CLICKED, this);

  lv_obj_t *retryLabel = lv_label_create(retryBtn);
  lv_label_set_text_static(retryLabel, "Coba Lagi");
  lv_obj_set_style_text_font(retryLabel, &lv_font_montserrat_14, 0);
  lv_obj_set_style_text_color(retryLabel, lv_color_hex(0xffffff), 0);
  lv_obj_center(retryLabel);
}

void QrisPaymentFlow::hideOverlay() {
  if (overlay_ != nullptr) {
    lv_obj_del(overlay_);
    overlay_ = nullptr;
  }
}

void QrisPaymentFlow::onRetryClicked(lv_event_t *event) {
  auto *flow = static_cast<QrisPaymentFlow *>(lv_event_get_user_data(event));
  if (flow != nullptr) {
    flow->retryRequested_ = true;
  }
}

void QrisPaymentFlow::onDismissClicked(lv_event_t *event) {
  auto *flow = static_cast<QrisPaymentFlow *>(lv_event_get_user_data(event));
  if (flow != nullptr) {
    flow->dismissRequested_ = true;
  }
}
