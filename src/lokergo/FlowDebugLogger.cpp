#include "FlowDebugLogger.h"

#include <Arduino.h>
#include <cstring>

#include "ui/eez-flow.h"
#include "ui/screens.h"
#include "ui/vars.h"

namespace {

struct FlowInputs {
  eez::Value locker;
  eez::Value phone;
  eez::Value newPin;
  eez::Value confirmedPin;
  eez::Value pickupPin;
};

FlowInputs &lastFlowInputs() {
  static FlowInputs inputs;
  return inputs;
}

const char *text(const eez::Value &value) {
  const char *result = value.getString();
  return result ? result : "";
}

size_t digits(const eez::Value &value) {
  return std::strlen(text(value));
}

const char *pinMatch(const FlowInputs &inputs) {
  if (digits(inputs.newPin) != 6 || digits(inputs.confirmedPin) != 6) {
    return "belum_lengkap";
  }
  return std::strcmp(text(inputs.newPin), text(inputs.confirmedPin)) == 0
             ? "cocok"
             : "tidak_cocok";
}

bool logInputChange(const char *name, const eez::Value &current,
                    const eez::Value &previous, bool isPin = false) {
  if (std::strcmp(text(current), text(previous)) == 0) {
    return false;
  }

  if (isPin) {
    const int count = static_cast<int>(digits(current));
    Serial.printf("[FLOW] %s=\"%.*s\" digit=%d\n", name, count, "******", count);
  } else {
    Serial.printf("[FLOW] %s=\"%s\"\n", name, text(current));
  }
  return true;
}

} // namespace

void FlowDebugLogger::tick() {
  FlowInputs &lastInputs = lastFlowInputs();
  using eez::flow::getGlobalVariable;
  const FlowInputs current{
      getGlobalVariable(FLOW_GLOBAL_VARIABLE_LOKERGO_LOKER),
      getGlobalVariable(FLOW_GLOBAL_VARIABLE_LOKERGO_HP),
      getGlobalVariable(FLOW_GLOBAL_VARIABLE_LOKERGO_PIN_BARU),
      getGlobalVariable(FLOW_GLOBAL_VARIABLE_LOKERGO_PIN_ULANG),
      getGlobalVariable(FLOW_GLOBAL_VARIABLE_LOKERGO_PIN_AMBIL),
  };

  logInputChange("loker", current.locker, lastInputs.locker);
  logInputChange("hp", current.phone, lastInputs.phone);
  const bool newPinChanged =
      logInputChange("pin_baru", current.newPin, lastInputs.newPin, true);
  const bool confirmationChanged = logInputChange(
      "pin_ulang", current.confirmedPin, lastInputs.confirmedPin, true);
  logInputChange("pin_ambil", current.pickupPin, lastInputs.pickupPin, true);
  if ((newPinChanged || confirmationChanged) &&
      lv_scr_act() == objects.loker_go_confirm_pin) {
    Serial.printf("[FLOW] validasi_pin=%s\n", pinMatch(current));
  }
  lastInputs = current;
}

void FlowDebugLogger::logScreenLoaded(int screenId) {
  const char *name = eez::flow::getLvglObjectNameFromIndexHook(screenId - 1);
  const eez::Value locker =
      eez::flow::getGlobalVariable(FLOW_GLOBAL_VARIABLE_LOKERGO_LOKER);
  Serial.printf("[FLOW] page=%s id=%d loker=\"%s\"\n",
                name ? name : "unknown", screenId, text(locker));

  const FlowInputs &lastInputs = lastFlowInputs();
  if (screenId == SCREEN_ID_QRIS_PAGE && digits(lastInputs.phone) != 0 &&
      digits(lastInputs.newPin) == 6 && digits(lastInputs.confirmedPin) == 6 &&
      std::strcmp(text(lastInputs.newPin), text(lastInputs.confirmedPin)) == 0) {
    // The confirm flow clears its inputs before changing to the QRIS screen.
    Serial.printf("[FLOW] qris_input loker=\"%s\" hp=\"%s\" pin_digit=%u "
                  "validasi_pin=%s\n",
                  text(locker), text(lastInputs.phone),
                  static_cast<unsigned>(digits(lastInputs.newPin)),
                  pinMatch(lastInputs));
  }
}

void FlowDebugLogger::begin() {
  for (int id = _SCREEN_ID_FIRST; id <= _SCREEN_ID_LAST; ++id) {
    lv_obj_t *screen = eez::flow::getLvglObjectFromIndexHook(id - 1);
    if (!screen) {
      continue;
    }
    lv_obj_add_event_cb(
        screen,
        [](lv_event_t *event) {
          logScreenLoaded(static_cast<int>(
              reinterpret_cast<intptr_t>(lv_event_get_user_data(event))));
        },
        LV_EVENT_SCREEN_LOADED, reinterpret_cast<void *>(static_cast<intptr_t>(id)));
    if (screen == lv_scr_act()) {
      logScreenLoaded(id);
    }
  }
  tick();
}
