#ifndef EEZ_LVGL_UI_SCREENS_H
#define EEZ_LVGL_UI_SCREENS_H

#include <lvgl.h>

#ifdef __cplusplus
extern "C" {
#endif

// Screens

enum ScreensEnum {
    _SCREEN_ID_FIRST = 1,
    SCREEN_ID_PRODUCT_PAGE = 1,
    SCREEN_ID_HOME_PAGE = 2,
    SCREEN_ID_QRIS_PAGE = 3,
    SCREEN_ID_PAYMENT_SUCCESS_PAGE = 4,
    SCREEN_ID_DEVICE_SETUP_PAGE = 5,
    SCREEN_ID_MAIN = 6,
    SCREEN_ID_PAYMENT_FAILED_PAGE = 7,
    _SCREEN_ID_LAST = 7
};

typedef struct _objects_t {
    lv_obj_t *product_page;
    lv_obj_t *home_page;
    lv_obj_t *qris_page;
    lv_obj_t *payment_success_page;
    lv_obj_t *device_setup_page;
    lv_obj_t *main;
    lv_obj_t *payment_failed_page;
    lv_obj_t *product_list_container;
    lv_obj_t *obj0;
    lv_obj_t *obj1;
    lv_obj_t *obj2;
    lv_obj_t *product_detail_panel;
    lv_obj_t *obj3;
    lv_obj_t *obj4;
    lv_obj_t *obj5;
    lv_obj_t *obj6;
    lv_obj_t *product_selected_name;
    lv_obj_t *product_selected_price;
    lv_obj_t *product_loading;
    lv_obj_t *obj7;
    lv_obj_t *obj8;
    lv_obj_t *obj9;
    lv_obj_t *obj10;
    lv_obj_t *obj11;
    lv_obj_t *obj12;
    lv_obj_t *obj13;
    lv_obj_t *obj14;
    lv_obj_t *obj15;
    lv_obj_t *obj16;
    lv_obj_t *obj17;
    lv_obj_t *obj18;
    lv_obj_t *obj19;
    lv_obj_t *obj20;
    lv_obj_t *obj21;
    lv_obj_t *obj22;
    lv_obj_t *obj23;
    lv_obj_t *obj24;
    lv_obj_t *obj25;
    lv_obj_t *obj26;
    lv_obj_t *obj27;
    lv_obj_t *obj28;
    lv_obj_t *obj29;
    lv_obj_t *obj30;
    lv_obj_t *obj31;
    lv_obj_t *obj32;
    lv_obj_t *obj33;
    lv_obj_t *obj34;
    lv_obj_t *obj35;
    lv_obj_t *obj36;
    lv_obj_t *obj37;
    lv_obj_t *obj38;
    lv_obj_t *obj39;
} objects_t;

extern objects_t objects;

void create_screen_product_page();
void tick_screen_product_page();

void create_screen_home_page();
void tick_screen_home_page();

void create_screen_qris_page();
void tick_screen_qris_page();

void create_screen_payment_success_page();
void tick_screen_payment_success_page();

void create_screen_device_setup_page();
void tick_screen_device_setup_page();

void create_screen_main();
void tick_screen_main();

void create_screen_payment_failed_page();
void tick_screen_payment_failed_page();

void tick_screen_by_id(enum ScreensEnum screenId);
void tick_screen(int screen_index);

void create_screens();

#ifdef __cplusplus
}
#endif

#endif /*EEZ_LVGL_UI_SCREENS_H*/