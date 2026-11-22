#include "AppState.h"

#include <Arduino.h>

AppState appState;

void AppState::reset() {
  price = 0;
  product_name = "NOT_SET";
  product_description = "NOT_SET";
}