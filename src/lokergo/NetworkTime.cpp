#include "NetworkTime.h"

#include <Arduino.h>
#include <WiFi.h>
#include <esp_sntp.h>
#include <time.h>

namespace {

constexpr uint32_t CHECK_INTERVAL_MS = 250;
constexpr uint32_t WIFI_RETRY_MS = 20000;
constexpr uint32_t NTP_WAIT_MS = 30000;

const char *wifiStatusText(wl_status_t status) {
  switch (status) {
    case WL_NO_SSID_AVAIL:
      return "SSID 2.4 GHz tidak ditemukan";
    case WL_CONNECT_FAILED:
      return "koneksi atau autentikasi gagal";
    case WL_CONNECTION_LOST:
      return "koneksi terputus";
    case WL_DISCONNECTED:
      return "belum terhubung";
    default:
      return "menunggu koneksi";
  }
}

} // namespace

void NetworkTime::begin() {
  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(false);
  Serial.printf("[WIFI] Menghubungkan ke \"%s\"\n", config_.ssid);
  WiFi.begin(config_.ssid, config_.password);
  lastWifiAttempt_ = millis();
}

void NetworkTime::tick() {
  const uint32_t now = millis();
  if (now - lastCheck_ < CHECK_INTERVAL_MS) {
    return;
  }
  lastCheck_ = now;

  const wl_status_t status = WiFi.status();
  if (status != WL_CONNECTED) {
    if (connected_) {
      connected_ = false;
      Serial.println("[WIFI] Koneksi terputus");
      lastWifiAttempt_ = now - WIFI_RETRY_MS;
    }
    if (now - lastWifiAttempt_ >= WIFI_RETRY_MS) {
      lastWifiAttempt_ = now;
      Serial.printf("[WIFI] %s, mencoba lagi \"%s\" (status=%d)\n",
                    wifiStatusText(status), config_.ssid, static_cast<int>(status));
      WiFi.reconnect();
    }
    return;
  }

  if (!connected_) {
    connected_ = true;
    const String ip = WiFi.localIP().toString();
    Serial.printf("[WIFI] Terhubung ke \"%s\", IP %s, RSSI %ld dBm\n",
                  config_.ssid, ip.c_str(), static_cast<long>(WiFi.RSSI()));

    esp_sntp_set_sync_status(SNTP_SYNC_STATUS_RESET);
    configTzTime(config_.timeZone, config_.ntpServer, config_.fallbackNtpServer);
    syncStarted_ = now;
    waitingForSync_ = true;
    Serial.printf("[NTP] Menunggu sinkronisasi dari %s atau %s\n",
                  config_.ntpServer, config_.fallbackNtpServer);
  }

  if (esp_sntp_get_sync_status() == SNTP_SYNC_STATUS_COMPLETED) {
    waitingForSync_ = false;
    const time_t timestamp = time(nullptr);
    struct tm localTime;
    char formattedTime[40];
    if (localtime_r(&timestamp, &localTime) &&
        strftime(formattedTime, sizeof(formattedTime), "%Y-%m-%d %H:%M:%S %Z",
                 &localTime) != 0) {
      Serial.printf("[NTP] Jam tersinkron %s\n", formattedTime);
    }
  } else if (waitingForSync_ && now - syncStarted_ >= NTP_WAIT_MS) {
    waitingForSync_ = false;
    Serial.println("[NTP] Belum tersinkron, klien NTP masih mencoba");
  }
}
