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

  // Synchronous request to create a QRIS payment via the backend API.
  Result createQris(const String &orderId, int32_t amount) const;
};
