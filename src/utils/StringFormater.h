#pragma once

#include <Arduino.h>

inline String getFormatRupiah(u32_t amount) {
  String rupiah = String(amount);
  int len = rupiah.length();
  String formatted = "";

  for (int i = 0; i < len; i++) {
    formatted += rupiah[i];
    if ((len - i - 1) % 3 == 0 && i != len - 1) {
      formatted += '.';
    }
  }

  return "Rp " + formatted;
}