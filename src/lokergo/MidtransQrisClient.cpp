#include "MidtransQrisClient.h"

#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <NetworkClientSecure.h>
#include <cstring>

namespace {

constexpr char BASE_URL[] = "https://api.midtrans.com/v2";
constexpr char SERVER_KEY_PLACEHOLDER[] = "REPLACE_WITH_MIDTRANS_SERVER_KEY";
// Replace this assignment with the production Server Key when configuring the client.
constexpr const char *SERVER_KEY = SERVER_KEY_PLACEHOLDER;
constexpr int32_t CONNECT_TIMEOUT_MS = 5000;
constexpr uint16_t READ_TIMEOUT_MS = 8000;
constexpr unsigned long TLS_TIMEOUT_SECONDS = 8;

using Error = MidtransQrisClient::Error;
using Status = MidtransQrisClient::PaymentStatus;
using Result = MidtransQrisClient::Result;

bool validOrderId(const String &orderId) {
  if (orderId.isEmpty() || orderId == "." || orderId == "..") {
    return false;
  }
  for (char c : orderId) {
    if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
          (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '~' ||
          c == '.')) {
      return false;
    }
  }
  return true;
}

Status parsePaymentStatus(const String &status) {
  if (status == "pending") return Status::Pending;
  if (status == "settlement") return Status::Settled;
  if (status == "expire") return Status::Expired;
  if (status == "cancel") return Status::Cancelled;
  if (status == "deny") return Status::Denied;
  if (status == "failure") return Status::Failed;
  if (status == "refund") return Status::Refunded;
  if (status == "partial_refund") return Status::PartiallyRefunded;
  return Status::Unknown;
}

} // namespace

MidtransQrisClient::Result MidtransQrisClient::chargeQris(
    const String &orderId, int32_t grossAmount, const String &acquirer) const {
  if (!validOrderId(orderId) || grossAmount <= 0 || acquirer.isEmpty()) {
    Result result;
    result.error = Error::InvalidInput;
    result.errorMessage = "Invalid order ID, amount, or QRIS acquirer";
    return result;
  }

  JsonDocument document;
  document["payment_type"] = "qris";
  document["transaction_details"]["order_id"] = orderId;
  document["transaction_details"]["gross_amount"] = grossAmount;
  document["qris"]["acquirer"] = acquirer;

  String payload;
  if (document.overflowed() || serializeJson(document, payload) == 0) {
    Result result;
    result.error = Error::InvalidInput;
    result.errorMessage = "Unable to encode charge payload";
    return result;
  }

  return request(String(BASE_URL) + "/charge", orderId, &payload);
}

MidtransQrisClient::Result
MidtransQrisClient::checkTransactionStatus(const String &orderId) const {
  if (!validOrderId(orderId)) {
    Result result;
    result.error = Error::InvalidInput;
    result.errorMessage = "Invalid order ID";
    return result;
  }

  return request(String(BASE_URL) + "/" + orderId + "/status", orderId);
}

MidtransQrisClient::Result
MidtransQrisClient::request(const String &url, const String &orderId,
                           const String *chargePayload) const {
  Result result;
  result.orderId = orderId;
  if (*SERVER_KEY == '\0' || std::strcmp(SERVER_KEY, SERVER_KEY_PLACEHOLDER) == 0) {
    result.error = Error::MissingServerKey;
    result.errorMessage = "Midtrans Server Key has not been configured";
    return result;
  }

  NetworkClientSecure tls;
  tls.useBuiltinCACertBundle();
  tls.setHandshakeTimeout(TLS_TIMEOUT_SECONDS);

  HTTPClient http;
  http.setConnectTimeout(CONNECT_TIMEOUT_MS);
  http.setTimeout(READ_TIMEOUT_MS);
  http.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);
  if (!http.begin(tls, url)) {
    result.error = Error::Transport;
    result.errorMessage = "Unable to initialize HTTPS request";
    return result;
  }
  http.setAuthorization(SERVER_KEY, "");
  http.addHeader("Accept", "application/json");
  if (chargePayload) {
    http.addHeader("Content-Type", "application/json");
  }

  const int code = chargePayload ? http.POST(*chargePayload) : http.GET();
  if (code <= 0) {
    http.end();
    result.error = Error::Transport;
    result.transportCode = code;
    result.errorMessage = HTTPClient::errorToString(code);
    return result;
  }
  result.httpStatus = code;
  const String body = http.getString();
  http.end();

  JsonDocument document;
  const DeserializationError jsonError = deserializeJson(document, body);
  if (!jsonError) {
    result.apiStatus = document["status_code"].as<int>();
    result.statusMessage = document["status_message"] | "";
  }

  if (code < 200 || code >= 300) {
    result.error = Error::Http;
    result.errorMessage = result.statusMessage.isEmpty()
                              ? String("HTTP ") + code
                              : result.statusMessage;
    return result;
  }
  if (jsonError) {
    result.error = Error::InvalidJson;
    result.errorMessage = jsonError.c_str();
    return result;
  }
  if (result.apiStatus < 200 || result.apiStatus >= 300) {
    result.error = result.apiStatus == 0 ? Error::InvalidResponse : Error::Api;
    result.errorMessage = result.statusMessage.isEmpty()
                              ? "Invalid Midtrans status code"
                              : result.statusMessage;
    return result;
  }

  result.orderId = document["order_id"] | "";
  result.transactionId = document["transaction_id"] | "";
  result.transactionStatus = document["transaction_status"] | "";
  result.grossAmount = document["gross_amount"] | "";
  result.currency = document["currency"] | "";
  result.paymentType = document["payment_type"] | "";
  result.fraudStatus = document["fraud_status"] | "";
  result.qrString = document["qr_string"] | "";
  result.expiryTime = document["expiry_time"] | "";

  if (result.orderId != orderId || result.transactionId.isEmpty() ||
      result.transactionStatus.isEmpty() || result.grossAmount.isEmpty() ||
      result.currency != "IDR" || result.paymentType != "qris") {
    result.error = Error::InvalidResponse;
    result.errorMessage = "Invalid or mismatched QRIS transaction data";
    return result;
  }

  result.paymentStatus = parsePaymentStatus(result.transactionStatus);
  for (JsonObjectConst action : document["actions"].as<JsonArrayConst>()) {
    const String name = action["name"] | "";
    const String actionUrl = action["url"] | "";
    if (actionUrl.isEmpty()) {
      continue;
    }
    if (name == "generate-qr-code") {
      result.qrImageUrl = actionUrl;
      break;
    }
    if (name == "generate-qr-code-v2") {
      result.qrImageUrl = actionUrl;
    }
  }

  if (chargePayload && result.paymentStatus == Status::Pending &&
      result.qrString.isEmpty() && result.qrImageUrl.isEmpty()) {
    result.error = Error::InvalidResponse;
    result.errorMessage = "QRIS charge response has no QR data";
  }
  return result;
}
