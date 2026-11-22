#ifndef PRODUCT_LIST_MANAGER_H
#define PRODUCT_LIST_MANAGER_H

#include "Product.h"
#include "state/AppState.h"
#include "ui/screens.h"
#include "utils/StringFormater.h"
#include <Arduino.h>
#include <lvgl.h>


class ProductListManager {
public:
  ProductListManager(lv_obj_t *container);

  void setup();
  void loadProducts(const Product products[], size_t count);

  const Product *getSelectedProduct() const;

private:
  lv_obj_t *container;

  void createProductItem(const Product &product, int index);
  const Product *selectedProduct = nullptr;

  static void productCardEventHandler(lv_event_t *e);
};

#endif