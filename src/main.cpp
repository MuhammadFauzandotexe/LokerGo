#include <Arduino.h>
#include <lvgl.h>

#include "lovyanGfxSetup.h"
#include "ui/actions.h"
#include "ui/screens.h"
#include "ui/ui.h"

#include "manager/product/Product.h"
#include "manager/product/ProductListManager.h"

#define TFT_HOR_RES SCREEN_WIDTH
#define TFT_VER_RES SCREEN_HEIGHT

/* LVGL draws into this buffer, 1/10 screen size usually works well. */
#define DRAW_BUF_SIZE (TFT_HOR_RES * TFT_VER_RES / 10)

static lv_color_t draw_buf[DRAW_BUF_SIZE];
static lv_disp_draw_buf_t draw_buf_obj;
static lv_disp_drv_t disp_drv;
static lv_indev_drv_t indev_drv;

LGFX tft;
// Produc
ProductListManager *productListManager = nullptr;
Product products[] = {
    // =========================
    // COLOR NEGATIVE FILM
    // =========================
    {"ABaaaaaaaaaaaaaaaaA", "ISO 200 • 36 EXP", 165000},
    {"Kodak Gold", "ISO 200 • 36 EXP", 165000},
    {"A B C", "ISO 200 • 36 EXP", 165000},
    {"Kodak Gold 200", "ISO 200 • 36 EXP", 165000},
    {"Kodak Gold 200", "ISO 200 • 24 EXP", 125000},
    {"Kodak Ultramax 400", "ISO 400 • 36 EXP", 175000},
    {"Kodak Ultramax 400", "ISO 400 • 24 EXP", 135000},
    {"Kodak ColorPlus 200", "ISO 200 • 36 EXP", 145000},

    // =========================
    // FUJIFILM
    // =========================
    {"Fujifilm Superia X-TRA 400", "ISO 400 • 36 EXP", 145000},
    {"Fujifilm 200", "ISO 200 • 36 EXP", 155000},
    {"Fujifilm C200", "ISO 200 • 36 EXP", 150000},

    // =========================
    // PROFESSIONAL FILM
    // =========================
    {"Kodak Portra 160", "ISO 160 • 36 EXP", 265000},
    {"Kodak Portra 400", "ISO 400 • 36 EXP", 275000},
    {"Kodak Portra 800", "ISO 800 • 36 EXP", 310000},
    {"Kodak Ektar 100", "ISO 100 • 36 EXP", 245000},
    {"Kodak Pro Image 100", "ISO 100 • 36 EXP", 190000},

    // =========================
    // BLACK & WHITE FILM
    // =========================
    {"Ilford HP5 Plus", "B&W • ISO 400 • 36 EXP", 155000},
    {"Ilford FP4 Plus", "B&W • ISO 125 • 36 EXP", 160000},
    {"Ilford Delta 100", "B&W • ISO 100 • 36 EXP", 185000},
    {"Ilford Delta 400", "B&W • ISO 400 • 36 EXP", 195000},
    {"Kodak Tri-X 400", "B&W • ISO 400 • 36 EXP", 205000},

    // =========================
    // MERCHANDISE
    // =========================
    {"Camera Keychain", "Camera Collectible", 35000},
    {"Film Roll Keychain", "35mm Film Collectible", 40000},
    {"Camera Strap", "Universal Camera Strap", 75000},
    {"Film Case", "35mm Roll Film Storage", 55000},
    {"Camera Pin Badge", "Collectible Metal Pin", 30000},
    {"Photography Sticker Pack", "10pcs Sticker Pack", 25000},
    {"Camera Cleaning Cloth", "Microfiber • 20x20 cm", 20000}};

const size_t PRODUCT_COUNT = sizeof(products) / sizeof(products[0]);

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

  Serial.printf("Display: %d x %d\n", tft.width(), tft.height());
  // loadProducts();
  productListManager = new ProductListManager(objects.product_list_container);

  productListManager->setup();
  productListManager->loadProducts(products, PRODUCT_COUNT);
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
}