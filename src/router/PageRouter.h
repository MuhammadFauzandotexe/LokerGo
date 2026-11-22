#pragma once
#include "ui/screens.h"
#include <lvgl.h>
class PageRouter {
public:
  static void showDeviceInitializationPage();
  static void showDeviceInitializationFailedPage();
  static void showHomePage();
};