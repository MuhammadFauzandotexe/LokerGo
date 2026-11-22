#pragma once
#include <Arduino.h>

class AppState {
public:
  int price = 0;
  String product_name = "NOT_SET";
  String product_description = "NOT_SET";

  void reset();
};
extern AppState appState;