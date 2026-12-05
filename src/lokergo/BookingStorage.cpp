#include "BookingStorage.h"

#include <Arduino.h>
#include <Preferences.h>
#include <cstring>

namespace {

constexpr char NVS_NAMESPACE[] = "lokergo_book";
constexpr uint32_t SLOT_MAGIC = 0x4C4B4742UL; // "LKGB"
constexpr uint16_t SLOT_VERSION = 1;

constexpr const char *LOCKER_CODES[BookingStorage::LOCKER_COUNT] = {
    "L01",
    "L02",
    "L03",
    "L04",
};

constexpr const char *SLOT_KEYS[BookingStorage::LOCKER_COUNT] = {
    "slot_0",
    "slot_1",
    "slot_2",
    "slot_3",
};

struct StoredSlot {
  uint32_t magic;
  uint16_t version;
  uint16_t reserved;
  BookingStorage::BookingRecord record;
};

void sanitizeString(char *buffer, size_t size) {
  if (size > 0) {
    buffer[size - 1] = '\0';
  }
}

void sanitizeRecord(BookingStorage::BookingRecord &record, uint8_t index) {
  sanitizeString(record.lockerCode, sizeof(record.lockerCode));
  sanitizeString(record.phone, sizeof(record.phone));
  sanitizeString(record.pin, sizeof(record.pin));
  sanitizeString(record.orderId, sizeof(record.orderId));
  sanitizeString(record.transactionId, sizeof(record.transactionId));
  if (record.active && record.lockerCode[0] == '\0') {
    snprintf(record.lockerCode, sizeof(record.lockerCode), "%s",
             BookingStorage::lockerCodeFromIndex(index));
  }
}

} // namespace

int BookingStorage::lockerIndexFromCode(const char *lockerCode) {
  if (lockerCode == nullptr) {
    return -1;
  }
  for (uint8_t i = 0; i < LOCKER_COUNT; ++i) {
    if (std::strcmp(lockerCode, LOCKER_CODES[i]) == 0) {
      return static_cast<int>(i);
    }
  }
  return -1;
}

const char *BookingStorage::lockerCodeFromIndex(uint8_t index) {
  return index < LOCKER_COUNT ? LOCKER_CODES[index] : "";
}

void BookingStorage::begin() {
  for (uint8_t i = 0; i < LOCKER_COUNT; ++i) {
    records_[i] = BookingRecord{};
  }

  Preferences prefs;
  if (!prefs.begin(NVS_NAMESPACE, true)) {
    Serial.println("[NVS] Belum ada data booking tersimpan");
    return;
  }

  for (uint8_t i = 0; i < LOCKER_COUNT; ++i) {
    if (!prefs.isKey(SLOT_KEYS[i])) {
      continue;
    }
    StoredSlot stored{};
    const size_t readBytes =
        prefs.getBytes(SLOT_KEYS[i], &stored, sizeof(stored));
    if (readBytes != sizeof(stored) || stored.magic != SLOT_MAGIC ||
        stored.version != SLOT_VERSION) {
      Serial.printf("[NVS] Data slot %s tidak valid, dilewati\n",
                    LOCKER_CODES[i]);
      continue;
    }
    sanitizeRecord(stored.record, i);
    if (stored.record.active) {
      records_[i] = stored.record;
    }
  }

  prefs.end();
  dumpToSerial();
}

bool BookingStorage::saveBooking(const BookingRecord &record) {
  const int index = lockerIndexFromCode(record.lockerCode);
  if (index < 0) {
    Serial.printf("[NVS] Gagal simpan booking, kode loker tidak valid: \"%s\"\n",
                  record.lockerCode);
    return false;
  }

  BookingRecord clean = record;
  clean.active = true;
  snprintf(clean.lockerCode, sizeof(clean.lockerCode), "%s",
           LOCKER_CODES[index]);
  sanitizeRecord(clean, static_cast<uint8_t>(index));

  if (!writeSlotToNvs(static_cast<uint8_t>(index), clean)) {
    return false;
  }

  records_[index] = clean;
  Serial.printf(
      "[NVS] Booking tersimpan loker=%s hp=%s order=%s nominal=%ld opened=%d\n",
      clean.lockerCode, clean.phone, clean.orderId,
      static_cast<long>(clean.amount), clean.opened ? 1 : 0);
  return true;
}

bool BookingStorage::markOpened(const char *lockerCode, int64_t openedAtEpoch) {
  const int index = lockerIndexFromCode(lockerCode);
  if (index < 0 || !records_[index].active) {
    return false;
  }

  BookingRecord updated = records_[index];
  updated.opened = true;
  updated.openedAtEpoch = openedAtEpoch;
  if (!writeSlotToNvs(static_cast<uint8_t>(index), updated)) {
    return false;
  }

  records_[index] = updated;
  Serial.printf("[NVS] Status loker %s diperbarui: sudah dibuka (epoch=%lld)\n",
                updated.lockerCode,
                static_cast<long long>(updated.openedAtEpoch));
  return true;
}

bool BookingStorage::clearBooking(uint8_t index) {
  if (index >= LOCKER_COUNT) {
    return false;
  }

  Preferences prefs;
  if (!prefs.begin(NVS_NAMESPACE, false)) {
    Serial.println("[NVS] Gagal membuka NVS untuk hapus booking");
    return false;
  }
  if (prefs.isKey(SLOT_KEYS[index])) {
    prefs.remove(SLOT_KEYS[index]);
  }
  prefs.end();

  records_[index] = BookingRecord{};
  Serial.printf("[NVS] Booking dihapus loker=%s\n", LOCKER_CODES[index]);
  return true;
}

bool BookingStorage::clearBooking(const char *lockerCode) {
  const int index = lockerIndexFromCode(lockerCode);
  if (index < 0) {
    return false;
  }
  return clearBooking(static_cast<uint8_t>(index));
}

bool BookingStorage::clearAll() {
  Preferences prefs;
  if (!prefs.begin(NVS_NAMESPACE, false)) {
    Serial.println("[NVS] Gagal membuka NVS untuk reset semua booking");
    return false;
  }
  const bool cleared = prefs.clear();
  prefs.end();

  for (uint8_t i = 0; i < LOCKER_COUNT; ++i) {
    records_[i] = BookingRecord{};
  }
  Serial.println("[NVS] Semua data booking telah dihapus");
  return cleared;
}

bool BookingStorage::hasBooking(uint8_t index) const {
  return index < LOCKER_COUNT && records_[index].active;
}

bool BookingStorage::hasBooking(const char *lockerCode) const {
  const int index = lockerIndexFromCode(lockerCode);
  return index >= 0 && records_[index].active;
}

bool BookingStorage::getBooking(uint8_t index, BookingRecord &out) const {
  if (index >= LOCKER_COUNT || !records_[index].active) {
    return false;
  }
  out = records_[index];
  return true;
}

bool BookingStorage::getBooking(const char *lockerCode,
                                BookingRecord &out) const {
  const int index = lockerIndexFromCode(lockerCode);
  if (index < 0) {
    return false;
  }
  return getBooking(static_cast<uint8_t>(index), out);
}

bool BookingStorage::verifyPin(const char *lockerCode, const char *pin) const {
  const int index = lockerIndexFromCode(lockerCode);
  if (index < 0 || !records_[index].active || pin == nullptr || *pin == '\0') {
    return false;
  }
  return std::strcmp(records_[index].pin, pin) == 0;
}

uint8_t BookingStorage::activeCount() const {
  uint8_t count = 0;
  for (uint8_t i = 0; i < LOCKER_COUNT; ++i) {
    if (records_[i].active) {
      ++count;
    }
  }
  return count;
}

void BookingStorage::dumpToSerial() const {
  const uint8_t count = activeCount();
  Serial.printf("[NVS] Memuat %u booking aktif dari NVS\n",
                static_cast<unsigned>(count));
  for (uint8_t i = 0; i < LOCKER_COUNT; ++i) {
    if (!records_[i].active) {
      continue;
    }
    const auto &r = records_[i];
    Serial.printf(
        "[NVS]   loker=%s hp=%s pin_set=%s order=%s nominal=%ld opened=%d\n",
        r.lockerCode, r.phone, r.pin[0] != '\0' ? "ya" : "tidak", r.orderId,
        static_cast<long>(r.amount), r.opened ? 1 : 0);
  }
}

bool BookingStorage::writeSlotToNvs(uint8_t index,
                                    const BookingRecord &record) {
  Preferences prefs;
  if (!prefs.begin(NVS_NAMESPACE, false)) {
    Serial.println("[NVS] Gagal membuka namespace NVS untuk menulis booking");
    return false;
  }

  StoredSlot stored{};
  stored.magic = SLOT_MAGIC;
  stored.version = SLOT_VERSION;
  stored.reserved = 0;
  stored.record = record;

  const size_t written = prefs.putBytes(SLOT_KEYS[index], &stored, sizeof(stored));
  prefs.end();

  if (written != sizeof(stored)) {
    Serial.printf("[NVS] Gagal menulis slot %s ke NVS (%u/%u byte)\n",
                  LOCKER_CODES[index], static_cast<unsigned>(written),
                  static_cast<unsigned>(sizeof(stored)));
    return false;
  }
  return true;
}
