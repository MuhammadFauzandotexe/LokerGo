#pragma once

#include <stdint.h>

class NetworkTime {
public:
  struct Config {
    const char *ssid;
    const char *password;
    const char *timeZone;
    const char *ntpServer;
    const char *fallbackNtpServer;
  };

  explicit NetworkTime(Config config) : config_(config) {}

  void begin();
  void tick();

private:
  Config config_;
  bool connected_ = false;
  bool waitingForSync_ = false;
  uint32_t lastCheck_ = 0;
  uint32_t lastWifiAttempt_ = 0;
  uint32_t syncStarted_ = 0;
};
