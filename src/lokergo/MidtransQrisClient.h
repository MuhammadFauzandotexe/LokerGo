#pragma once

#include <Arduino.h>

class MidtransQrisClient {
public:
  enum class Error {
    None,
    InvalidInput,
    MissingCredentials,
    Transport,
    Http,
    InvalidJson,
    InvalidResponse,
  };

  enum class PaymentStatus {
    Unknown,
    Pending,
    Settled,
    Captured,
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
    String errorMessage;

    String orderId;
    String token;
    String redirectUrl;
    String inquiryUrl;
    String qrString;
    String qrisUrl;
    String expiryTime;

    bool ok() const { return error == Error::None; }
  };

  struct StatusResult {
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
    String paymentType;
    String fraudStatus;

    bool ok() const { return error == Error::None; }
    bool isPaid() const {
      return paymentStatus == PaymentStatus::Settled ||
             (paymentStatus == PaymentStatus::Captured &&
              fraudStatus != "deny");
    }
    bool isTerminalFailure() const {
      return paymentStatus == PaymentStatus::Expired ||
             paymentStatus == PaymentStatus::Cancelled ||
             paymentStatus == PaymentStatus::Denied ||
             paymentStatus == PaymentStatus::Failed;
    }
  };

  // Synchronous request to create a QRIS payment via the backend API.
  Result createQris(const String &orderId, int32_t amount) const;

  // Synchronous request to check payment status via inquiry_url.
  StatusResult checkTransactionStatus(const String &inquiryUrl) const;
};
