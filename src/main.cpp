#include <Arduino.h>
#include <lvgl.h>
#include <cstring>

#include "lovyanGfxSetup.h"
#include "ui/actions.h"
#include "ui/eez-flow.h"
#include "ui/screens.h"
#include "ui/ui.h"
#include "ui/vars.h"

#define TFT_HOR_RES SCREEN_WIDTH
#define TFT_VER_RES SCREEN_HEIGHT

/* LVGL draws into this buffer, 1/10 screen size usually works well. */
#define DRAW_BUF_SIZE (TFT_HOR_RES * TFT_VER_RES / 10)

static lv_color_t draw_buf[DRAW_BUF_SIZE];
static lv_disp_draw_buf_t draw_buf_obj;
static lv_disp_drv_t disp_drv;
static lv_indev_drv_t indev_drv;

LGFX tft;
extern "C" {
lv_event_t g_eez_event;
bool g_eez_event_is_available = false;
}

namespace {

struct FlowInputs {
  eez::Value locker;
  eez::Value phone;
  eez::Value newPin;
  eez::Value confirmedPin;
  eez::Value pickupPin;
};

FlowInputs lastInputs;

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

void logFlowChanges() {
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

void logScreenLoaded(int screenId) {
  const char *name = eez::flow::getLvglObjectNameFromIndexHook(screenId - 1);
  const eez::Value locker =
      eez::flow::getGlobalVariable(FLOW_GLOBAL_VARIABLE_LOKERGO_LOKER);
  Serial.printf("[FLOW] page=%s id=%d loker=\"%s\"\n",
                name ? name : "unknown", screenId, text(locker));

  if (screenId == SCREEN_ID_QRIS_PAGE) {
    // The confirm flow clears its inputs before changing to the QRIS screen.
    Serial.printf("[FLOW] qris_input loker=\"%s\" hp=\"%s\" pin_digit=%u "
                  "validasi_pin=%s\n",
                  text(locker), text(lastInputs.phone),
                  static_cast<unsigned>(digits(lastInputs.newPin)),
                  pinMatch(lastInputs));
  }
}

void registerFlowScreenLogs() {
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
}

} // namespace

#if LV_USE_LOG != 0
void my_print(lv_log_level_t level, const char *buf) {
  LV_UNUSED(level);
  Serial.println(buf);
  Serial.flush();
}
#endif

/* LVGL calls it when a rendered image needs to copied to the display. */
void my_disp_flush(lv_disp_drv_t *disp_drv, const lv_area_t *area,
                   lv_color_t *color_p) {
  uint32_t w = lv_area_get_width(area);
  uint32_t h = lv_area_get_height(area);
  tft.startWrite();
  tft.setAddrWindow(area->x1, area->y1, w, h);
  tft.writePixels((lgfx::rgb565_t *)color_p, w * h);
  tft.endWrite();

  /* Call it to tell LVGL you are ready. */
  lv_disp_flush_ready(disp_drv);
}

/* Read the touchpad. */
void my_touchpad_read(lv_indev_drv_t *indev_drv, lv_indev_data_t *data) {
  uint16_t touchX, touchY;
  bool touched = tft.getTouch(&touchX, &touchY);

  if (!touched) {
    data->state = LV_INDEV_STATE_REL;
  } else {
    data->state = LV_INDEV_STATE_PR;
    data->point.x = touchX;
    data->point.y = touchY;
#if 0
    Serial.printf("x: %03d, y: %03d\n", data->point.x, data->point.y);
#endif
  }
}

void setup() {
  String LVGL_Arduino = "Hello Arduino ";
  LVGL_Arduino += String('V') + lv_version_major() + "." + lv_version_minor() +
                  "." + lv_version_patch();

  Serial.begin(115200);
  Serial.println(LVGL_Arduino);

  tft.begin();
  tft.setRotation(0);
  tft.setBrightness(255);

  lv_init();

  /* Register print function for debugging. */
#if LV_USE_LOG != 0
  lv_log_register_print_cb(my_print);
#endif

  /* Initialize the display buffer and driver. */
  lv_disp_draw_buf_init(&draw_buf_obj, draw_buf, NULL, DRAW_BUF_SIZE);

  lv_disp_drv_init(&disp_drv);

  // Resolusi fisik LCD
  disp_drv.hor_res = TFT_HOR_RES;
  disp_drv.ver_res = TFT_VER_RES;

  disp_drv.flush_cb = my_disp_flush;
  disp_drv.draw_buf = &draw_buf_obj;

  // Built-in software rotation LVGL
  disp_drv.sw_rotate = 1;
  disp_drv.rotated = LV_DISP_ROT_90;

  lv_disp_drv_register(&disp_drv);

  /* Initialize the input device driver. */
  lv_indev_drv_init(&indev_drv);
  indev_drv.type =
      LV_INDEV_TYPE_POINTER; /* Touchpad should have POINTER type */
  indev_drv.read_cb = my_touchpad_read;
  lv_indev_drv_register(&indev_drv);

  Serial.println("Setup done");

#if 0
  /* Create a simple label. */
  lv_obj_t *label = lv_label_create( lv_scr_act() );
  lv_label_set_text( label, "Hello Arduino, I'm LVGL!" );
  lv_obj_align( label, LV_ALIGN_CENTER, 0, 0 );
#endif
  ui_init();
  registerFlowScreenLogs();
  logFlowChanges();

  Serial.printf("Display: %d x %d\n", tft.width(), tft.height());
  lv_scr_load_anim(objects.main, LV_SCR_LOAD_ANIM_MOVE_RIGHT, 300, 0, false);
}

void loop() {
  static uint32_t last_tick = 0;
  uint32_t now = millis();

  if (now - last_tick >= 5) {
    lv_tick_inc(now - last_tick);
    last_tick = now;
  }

  lv_timer_handler();
  ui_tick();
  logFlowChanges();
}
