#include "ProductListManager.h"

#include <stdio.h>

ProductListManager::ProductListManager(lv_obj_t *container)
    : container(container) {}

void ProductListManager::productCardEventHandler(lv_event_t *e) {

  if (lv_event_get_code(e) != LV_EVENT_CLICKED) {
    return;
  }

  lv_obj_t *card = lv_event_get_target(e);

  Product *product = (Product *)lv_obj_get_user_data(card);

  ProductListManager *manager = (ProductListManager *)lv_event_get_user_data(e);

  if (manager == nullptr || product == nullptr) {
    return;
  }

  manager->selectedProduct = product;
  appState.price = product->price;
  appState.product_name = product->name;
  appState.product_description = product->description;

  lv_label_set_long_mode(objects.product_selected_name, LV_LABEL_LONG_WRAP);
  lv_obj_set_width(objects.product_selected_name, 200);
  lv_obj_set_style_text_align(objects.product_selected_name,
                              LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);

  lv_label_set_text(objects.product_selected_name,
                    appState.product_name.c_str());

  lv_label_set_text(objects.product_selected_price,
                    getFormatRupiah(appState.price).c_str());

  Serial.println("===== PRODUCT SELECTED =====");
  Serial.printf("Nama   : %s\n", product->name);
  Serial.printf("Detail : %s\n", product->description);
  Serial.printf("Harga  : Rp %d\n", product->price);
  Serial.println("============================");

  lv_obj_clear_flag(objects.product_detail_panel, LV_OBJ_FLAG_HIDDEN);
}

void ProductListManager::setup() {
  if (container == nullptr) {
    return;
  }

  // Gunakan Flex Layout
  lv_obj_set_layout(container, LV_LAYOUT_FLEX);

  // Susun produk vertikal
  lv_obj_set_flex_flow(container, LV_FLEX_FLOW_COLUMN);

  // Jarak antar card
  lv_obj_set_style_pad_row(container, 8, 0);

  // Padding container
  lv_obj_set_style_pad_top(container, 4, 0);
  lv_obj_set_style_pad_bottom(container, 4, 0);
  lv_obj_set_style_pad_left(container, 4, 0);
  lv_obj_set_style_pad_right(container, 4, 0);

  // Alignment Flex
  lv_obj_set_flex_align(container, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                        LV_FLEX_ALIGN_START);

  // Vertical scroll
  lv_obj_set_scroll_dir(container, LV_DIR_VER);

  lv_obj_set_scrollbar_mode(container, LV_SCROLLBAR_MODE_AUTO);
}

void ProductListManager::createProductItem(const Product &product, int index) {
  if (container == nullptr) {
    return;
  }

  lv_obj_t *card = lv_btn_create(container);

  // Simpan pointer Product pada card
  lv_obj_set_user_data(card, (void *)&product);

  // Event ketika card ditekan
  lv_obj_add_event_cb(card, productCardEventHandler, LV_EVENT_CLICKED, this);

  lv_obj_set_width(card, LV_PCT(100));
  lv_obj_set_height(card, 80);

  // Jangan biarkan Flex mengubah ukuran card
  lv_obj_set_flex_grow(card, 0);

  // Border radius
  lv_obj_set_style_radius(card, 12, 0);

  // Syle============================================================================================

  // Background putih
  lv_obj_set_style_bg_color(card, lv_color_hex(0xFFFFFF), LV_PART_MAIN);

  lv_obj_set_style_bg_opa(card, LV_OPA_COVER, LV_PART_MAIN);

  // Border soft blue/gray
  lv_obj_set_style_border_width(card, 1, LV_PART_MAIN);

  lv_obj_set_style_border_color(card, lv_color_hex(0xD9E6F2), LV_PART_MAIN);

  // Saat disentuh
  lv_obj_set_style_bg_color(card, lv_color_hex(0xEAF4FF),
                            LV_PART_MAIN | LV_STATE_PRESSED);

  lv_obj_set_style_border_color(card, lv_color_hex(0x5BA7E8),
                                LV_PART_MAIN | LV_STATE_PRESSED);

  // end
  // style=====================================================================================

  // Nama produk
  lv_obj_t *name = lv_label_create(card);

  lv_obj_set_style_text_color(name, lv_color_hex(0x1F2937), LV_PART_MAIN);

  lv_label_set_text(name, product.name);

  lv_obj_align(name, LV_ALIGN_TOP_LEFT, 12, 8);

  // Harga produk
  lv_obj_t *price = lv_label_create(card);

  lv_obj_set_style_text_color(price, lv_color_hex(0x617A8F), LV_PART_MAIN);
  char priceText[32];

  snprintf(priceText, sizeof(priceText), "Rp %d", product.price);

  lv_label_set_text(price, priceText);

  lv_obj_align(price, LV_ALIGN_TOP_LEFT, 12, 40);
}

void ProductListManager::loadProducts(const Product products[], size_t count) {
  if (container == nullptr) {
    return;
  }

  // Hapus product card sebelumnya
  lv_obj_clean(container);

  lv_obj_add_flag(objects.product_detail_panel, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(objects.product_loading, LV_OBJ_FLAG_HIDDEN);

  for (size_t i = 0; i < count; i++) {
    createProductItem(products[i], i);
  }
}

const Product *ProductListManager::getSelectedProduct() const {
  return selectedProduct;
}
