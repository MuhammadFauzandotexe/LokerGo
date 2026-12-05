#include "MidtransQrisClient.h"

#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <NetworkClientSecure.h>
#include <base64.h>

namespace {

constexpr char QRIS_API_ORIGIN[] = "https://api.runtimebug.online/";
constexpr char QRIS_ENDPOINT[] = "https://api.runtimebug.online/api/payments/qris";
constexpr char AUTH_USERNAME[] = "muhammad-fauzan";
constexpr char AUTH_PASSWORD[] = "muhammad-fauzan@123";
constexpr int32_t CONNECT_TIMEOUT_MS = 5000;
constexpr uint16_t READ_TIMEOUT_MS = 10000;
constexpr unsigned long TLS_TIMEOUT_SECONDS = 8;

using Error = MidtransQrisClient::Error;
using PaymentStatus = MidtransQrisClient::PaymentStatus;
using Result = MidtransQrisClient::Result;
using StatusResult = MidtransQrisClient::StatusResult;

bool validOrderId(const String &orderId) {
  if (orderId.isEmpty()) {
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

PaymentStatus parsePaymentStatus(const String &status) {
  if (status == "pending") return PaymentStatus::Pending;
  if (status == "settlement") return PaymentStatus::Settled;
  if (status == "capture") return PaymentStatus::Captured;
  if (status == "expire") return PaymentStatus::Expired;
  if (status == "cancel") return PaymentStatus::Cancelled;
  if (status == "deny") return PaymentStatus::Denied;
  if (status == "failure") return PaymentStatus::Failed;
  if (status == "refund") return PaymentStatus::Refunded;
  if (status == "partial_refund") return PaymentStatus::PartiallyRefunded;
  return PaymentStatus::Unknown;
}

String encodeBasicAuth() {
  String encoded = base64::encode(String(AUTH_USERNAME) + ":" + AUTH_PASSWORD);
  encoded.replace("\r", "");
  encoded.replace("\n", "");
  return encoded;
}

const char *extractJsonErrorMessage(const JsonDocument &response) {
  const char *message = response["message"] | "";
  if (*message == '\0') {
    message = response["error"] | "";
  }
  if (*message == '\0') {
    message = response["status_message"] | "";
  }
  if (*message == '\0') {
    message = response["error_messages"][0] | "";
  }
  return message;
}

template <typename T>
T failure(T result, Error error, const char *message) {
  result.error = error;
  result.errorMessage = message;
  return result;
}

} // namespace

MidtransQrisClient::Result MidtransQrisClient::createQris(
    const String &orderId, int32_t amount) const {
  Result result;
  result.orderId = orderId;

  if (!validOrderId(orderId) || amount <= 0) {
    return failure(result, Error::InvalidInput, "Invalid order ID or amount");
  }
  if (*AUTH_USERNAME == '\0' || *AUTH_PASSWORD == '\0') {
    return failure(result, Error::MissingCredentials,
                   "QRIS API credentials have not been configured");
  }

  JsonDocument requestDoc;
  requestDoc["order_id"] = orderId;
  requestDoc["amount"] = amount;

  String payload;
  if (requestDoc.overflowed() || serializeJson(requestDoc, payload) == 0) {
    return failure(result, Error::InvalidInput,
                   "Unable to encode QRIS request payload");
  }

  const String encodedCredentials = encodeBasicAuth();
  if (encodedCredentials.isEmpty()) {
    return failure(result, Error::InvalidInput,
                   "Unable to encode QRIS API credentials");
  }

  NetworkClientSecure tls;
  tls.useBuiltinCACertBundle();
  tls.setHandshakeTimeout(TLS_TIMEOUT_SECONDS);

  HTTPClient http;
  http.setConnectTimeout(CONNECT_TIMEOUT_MS);
  http.setTimeout(READ_TIMEOUT_MS);
  http.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);
  if (!http.begin(tls, QRIS_ENDPOINT)) {
    return failure(result, Error::Transport,
                   "Unable to initialize HTTPS request");
  }

  http.addHeader("Authorization", String("Basic ") + encodedCredentials);
  http.addHeader("Accept", "application/json");
  http.addHeader("Content-Type", "application/json");

  const int code = http.POST(payload);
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

  JsonDocument response;
  const DeserializationError jsonError = deserializeJson(response, body);

  if (code < 200 || code >= 300) {
    result.error = Error::Http;
    result.errorMessage = String("HTTP ") + code;
    if (!jsonError) {
      const char *message = extractJsonErrorMessage(response);
      if (*message != '\0') {
        result.errorMessage = message;
      }
    }
    return result;
  }

  if (jsonError) {
    return failure(result, Error::InvalidJson, jsonError.c_str());
  }

  result.token = response["token"] | "";
  result.redirectUrl = response["redirect_url"] | "";
  result.inquiryUrl = response["inquiry_url"] | "";
  result.qrString = response["qr_string"] | "";
  result.qrisUrl = response["qris_url"] | "";
  result.expiryTime = response["expiry_time"] | "";

  if (result.token.isEmpty()) {
    return failure(result, Error::InvalidResponse,
                   "QRIS response is missing token");
  }
  if (result.inquiryUrl.isEmpty()) {
    return failure(result, Error::InvalidResponse,
                   "QRIS response is missing inquiry_url");
  }
  if (result.qrString.isEmpty()) {
    return failure(result, Error::InvalidResponse,
                   "QRIS response is missing qr_string");
  }
  if (result.expiryTime.isEmpty()) {
    return failure(result, Error::InvalidResponse,
                   "QRIS response is missing expiry_time");
  }

  return result;
}

MidtransQrisClient::StatusResult
MidtransQrisClient::checkTransactionStatus(const String &inquiryUrl) const {
  StatusResult result;
  if (!inquiryUrl.startsWith("https://")) {
    return failure(result, Error::InvalidInput, "Invalid inquiry URL");
  }

  NetworkClientSecure tls;
  tls.useBuiltinCACertBundle();
  tls.setHandshakeTimeout(TLS_TIMEOUT_SECONDS);

  HTTPClient http;
  http.setConnectTimeout(CONNECT_TIMEOUT_MS);
  http.setTimeout(READ_TIMEOUT_MS);
  http.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);
  if (!http.begin(tls, inquiryUrl)) {
    return failure(result, Error::Transport,
                   "Unable to initialize inquiry HTTPS request");
  }

  if (inquiryUrl.startsWith(QRIS_API_ORIGIN) && *AUTH_USERNAME != '\0' &&
      *AUTH_PASSWORD != '\0') {
    const String encodedCredentials = encodeBasicAuth();
    if (!encodedCredentials.isEmpty()) {
      http.addHeader("Authorization", String("Basic ") + encodedCredentials);
    }
  }
  http.addHeader("Accept", "application/json");

  const int code = http.GET();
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

  JsonDocument response;
  const DeserializationError jsonError = deserializeJson(response, body);
  if (!jsonError) {
    result.apiStatus = response["status_code"].as<int>();
    result.statusMessage = response["status_message"] | "";
    result.orderId = response["order_id"] | "";
    result.transactionId = response["transaction_id"] | "";
    result.transactionStatus = response["transaction_status"] | "";
    result.grossAmount = response["gross_amount"] | "";
    result.paymentType = response["payment_type"] | "";
    result.fraudStatus = response["fraud_status"] | "";
    result.paymentStatus = parsePaymentStatus(result.transactionStatus);
    if (result.paymentStatus == PaymentStatus::Unknown &&
        result.apiStatus == 407) {
      result.paymentStatus = PaymentStatus::Expired;
    }
  }

  if (code < 200 || code >= 300) {
    if (!jsonError && result.paymentStatus != PaymentStatus::Unknown) {
      return result;
    }
    result.error = Error::Http;
    result.errorMessage = String("HTTP ") + code;
    if (!jsonError) {
      const char *message = extractJsonErrorMessage(response);
      if (*message != '\0') {
        result.errorMessage = message;
      }
    }
    return result;
  }

  if (jsonError) {
    return failure(result, Error::InvalidJson, jsonError.c_str());
  }

  if (result.paymentStatus == PaymentStatus::Unknown &&
      result.transactionStatus.isEmpty()) {
    return failure(result, Error::InvalidResponse,
                   "Inquiry response is missing transaction_status");
  }

  return result;
}
