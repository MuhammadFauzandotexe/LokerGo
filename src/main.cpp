#include <Arduino.h>
#include <lvgl.h>

#include "lokergo/BookingStorage.h"
#include "lokergo/FlowDebugLogger.h"
#include "lokergo/LockerAvailability.h"
#include "lokergo/LockerOpenFlow.h"
#include "lokergo/LockerPickupFlow.h"
#include "lokergo/NetworkTime.h"
#include "lokergo/QrisPaymentFlow.h"
#include "lovyanGfxSetup.h"
#include "ui/actions.h"
#include "ui/screens.h"
#include "ui/ui.h"

// Set to false to disable EEZ Flow debug logs.
static constexpr bool ENABLE_FLOW_DEBUG_LOG = true;

static constexpr NetworkTime::Config NETWORK_CONFIG{
    "WIFI LT 2",
    "wifilt02",
    "WIB-7",
    "0.id.pool.ntp.org",
    "1.id.pool.ntp.org",
};
static NetworkTime networkTime(NETWORK_CONFIG);

// Keep this amount aligned with the tariff shown on the TFT.
static constexpr int32_t DEPOSIT_FEE_IDR = 100;
static constexpr uint32_t QRIS_INQUIRY_INTERVAL_MS = 3UL * 1000UL;
static constexpr uint32_t QRIS_INQUIRY_TIMEOUT_MS = 3UL * 60UL * 1000UL;
static constexpr QrisPaymentFlow::Config QRIS_CONFIG{
    DEPOSIT_FEE_IDR,
    QRIS_INQUIRY_INTERVAL_MS,
    QRIS_INQUIRY_TIMEOUT_MS,
};
static BookingStorage bookingStorage;
static QrisPaymentFlow qrisPaymentFlow(QRIS_CONFIG);
static LockerAvailability lockerAvailability;
static constexpr uint32_t DEPOSIT_DONE_AUTO_HOME_MS = 10UL * 1000UL;
static LockerOpenFlow lockerOpenFlow(
    LockerOpenFlow::Config{DEPOSIT_DONE_AUTO_HOME_MS});
static LockerPickupFlow lockerPickupFlow(
    LockerPickupFlow::Config{DEPOSIT_DONE_AUTO_HOME_MS});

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
  bookingStorage.begin();
  lockerAvailability.begin(&bookingStorage);
  qrisPaymentFlow.begin(&bookingStorage, &lockerAvailability);
  lockerOpenFlow.begin(&bookingStorage);
  lockerPickupFlow.begin(&bookingStorage, &lockerAvailability);
  if constexpr (ENABLE_FLOW_DEBUG_LOG) {
    FlowDebugLogger::begin();
  }

  Serial.printf("Display: %d x %d\n", tft.width(), tft.height());
  lv_scr_load_anim(objects.main, LV_SCR_LOAD_ANIM_MOVE_RIGHT, 300, 0, false);
  networkTime.begin();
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
  qrisPaymentFlow.tick();
  lockerOpenFlow.tick();
  lockerPickupFlow.tick();
  if constexpr (ENABLE_FLOW_DEBUG_LOG) {
    FlowDebugLogger::tick();
  }
  networkTime.tick();
}
