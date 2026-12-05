#pragma once

#include <stdint.h>

class BookingStorage {
public:
  static constexpr uint8_t LOCKER_COUNT = 4;

  struct BookingRecord {
    bool active = false;
    bool opened = false;
    char lockerCode[4]{};
    char phone[24]{};
    char pin[8]{};
    char orderId[48]{};
    char transactionId[48]{};
    int32_t amount = 0;
    int64_t paidAtEpoch = 0;
    int64_t openedAtEpoch = 0;
  };

  static int lockerIndexFromCode(const char *lockerCode);
  static const char *lockerCodeFromIndex(uint8_t index);

  // Load persisted bookings from ESP32 NVS on boot.
  void begin();

  bool saveBooking(const BookingRecord &record);
  bool markOpened(const char *lockerCode, int64_t openedAtEpoch);
  bool clearBooking(uint8_t index);
  bool clearBooking(const char *lockerCode);
  bool clearAll();

  bool hasBooking(uint8_t index) const;
  bool hasBooking(const char *lockerCode) const;
  bool getBooking(uint8_t index, BookingRecord &out) const;
  bool getBooking(const char *lockerCode, BookingRecord &out) const;
  bool verifyPin(const char *lockerCode, const char *pin) const;
  uint8_t activeCount() const;

  void dumpToSerial() const;

private:
  bool writeSlotToNvs(uint8_t index, const BookingRecord &record);

  BookingRecord records_[LOCKER_COUNT]{};
};
