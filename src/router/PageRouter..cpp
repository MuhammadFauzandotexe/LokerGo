#include "PageRouter.h"

namespace {
constexpr uint32_t ANIM_TIME_MS = 300;
constexpr uint32_t ANIM_DELAY_MS = 0;
} // namespace

void PageRouter::showDeviceInitializationPage() {
  //   lv_scr_load_anim(objects.device_initialization,
  //   LV_SCR_LOAD_ANIM_MOVE_RIGHT,
  //                    ANIM_TIME_MS, ANIM_DELAY_MS, false);
}

void PageRouter::showDeviceInitializationFailedPage() {
  //   lv_scr_load_anim(objects.device_initialized_failed,
  //                    LV_SCR_LOAD_ANIM_MOVE_RIGHT, ANIM_TIME_MS,
  //                    ANIM_DELAY_MS, false);
}

void PageRouter::showHomePage() {
  lv_scr_load_anim(objects.main, LV_SCR_LOAD_ANIM_MOVE_RIGHT, ANIM_TIME_MS,
                   ANIM_DELAY_MS, false);
}