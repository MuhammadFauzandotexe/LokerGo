#pragma once

#include <Arduino.h>

class MidtransQrisClient {
public:
  enum class Error {
    None,
    InvalidInput,
    MissingServerKey,
    Transport,
    Http,
    InvalidJson,
    Api,
    InvalidResponse,
  };

  enum class PaymentStatus {
    Unknown,
    Pending,
    Settled,
    Expired,
    Cancelled,
    Denied,
    Failed,
    Refunded,
    PartiallyRefunded,
  };

  struct Result {
    Error error = Error::None;
    int httpStatus = 0;
    int transportCode = 0;
    int apiStatus = 0;
    String errorMessage;
    String statusMessage;

    PaymentStatus paymentStatus = PaymentStatus::Unknown;
    String transactionStatus;
    String orderId;
    String transactionId;
    String grossAmount;
    String currency;
    String paymentType;
    String fraudStatus;

    String qrString;
    String qrImageUrl;
    String expiryTime;

    // A successful request can still represent a pending or expired payment.
    bool ok() const { return error == Error::None; }
  };

  // These synchronous methods make one request per call.
  Result chargeQris(const String &orderId, int32_t grossAmount,
                    const String &acquirer = "gopay") const;
  Result checkTransactionStatus(const String &orderId) const;

private:
  Result request(const String &url, const String &orderId,
                 const String *chargePayload = nullptr) const;
};
