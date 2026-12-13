#include "ui/ui.hpp"

#include "esp_lv_adapter.h"
#include "modules/display/display.hpp"
#include "platform/display/display_service.hpp"

namespace t_lucky {
namespace {

constexpr uint8_t tStartupBrightnessPercent = 30;
constexpr uint32_t tBackgroundColor = 0xF8EFED;
constexpr uint32_t tClockCardColor = 0xFFFBFA;
constexpr uint32_t tButtonColor = 0xECD8D8;
constexpr uint32_t tAccentColor = 0x98636F;
constexpr uint32_t tTextColor = 0x48363C;

// 页 0 为时钟，页 1 为功能入口，切页时复用这两个页面。
lv_obj_t *pages[2]{};

// LVGL 识别到页面手势时，在 LVGL 任务中调用。
void onPageGesture(lv_event_t *event) {
  // 1. 确认手势来自注册时绑定的触摸设备
  auto *touch = lv_event_get_indev(event);
  if (!touch || touch != lv_event_get_user_data(event)) {
    return;
  }

  // 2. 根据当前页和滑动方向选择目标页
  auto *current = lv_display_get_screen_active(lv_indev_get_display(touch));
  const auto direction = lv_indev_get_gesture_dir(touch);
  lv_obj_t *next = nullptr;
  if (current == pages[0] && direction == LV_DIR_LEFT) {
    next = pages[1];
  } else if (current == pages[1] && direction == LV_DIR_RIGHT) {
    next = pages[0];
  }

  // 3. 切换页面，并忽略松手前的后续按压
  if (next) {
    lv_indev_wait_release(touch);
    lv_screen_load(next);
  }
}

void styleSurface(lv_obj_t *object, uint32_t color, int32_t radius) {
  lv_obj_remove_style_all(object);
  lv_obj_set_style_bg_color(object, lv_color_hex(color), 0);
  lv_obj_set_style_bg_opa(object, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(object, radius, 0);
  lv_obj_remove_flag(object, LV_OBJ_FLAG_SCROLLABLE);
}

lv_obj_t *createLabel(lv_obj_t *parent, const char *text, const lv_font_t *font,
                      uint32_t color) {
  // 1. 创建标签
  auto *label = lv_label_create(parent);
  if (!label) {
    return nullptr;
  }

  // 2. 借用常驻文本，设置字体和颜色
  lv_label_set_text_static(label, text);
  lv_obj_set_style_text_font(label, font, 0);
  lv_obj_set_style_text_color(label, lv_color_hex(color), 0);
  return label;
}

lv_obj_t *createPage(lv_indev_t *touch) {
  // 1. 创建独立页面
  auto *page = lv_obj_create(nullptr);
  if (!page) {
    return nullptr;
  }

  // 2. 设置背景并绑定手势回调，失败时删除页面
  styleSurface(page, tBackgroundColor, 0);
  if (!lv_obj_add_event_cb(page, onPageGesture, LV_EVENT_GESTURE, touch)) {
    lv_obj_delete(page);
    return nullptr;
  }
  return page;
}

lv_obj_t *createClockPage(lv_indev_t *touch) {
  // 1. 创建时钟页
  auto *page = createPage(touch);
  if (!page) {
    return nullptr;
  }

  // 2. 创建圆角卡片并居中
  auto *card = lv_obj_create(page);
  if (!card) {
    lv_obj_delete(page);
    return nullptr;
  }

  styleSurface(card, tClockCardColor, 30);
  lv_obj_set_size(card, 336, 176);
  lv_obj_center(card);

  // 3. 创建时间、日期和电量占位文字
  auto *time = createLabel(card, "--:--", &lv_font_montserrat_36, tTextColor);
  auto *date = createLabel(card, "-- / --", &lv_font_montserrat_18, tAccentColor);
  auto *battery = createLabel(page, "--%", &lv_font_montserrat_18, tAccentColor);
  if (!time || !date || !battery) {
    lv_obj_delete(page);
    return nullptr;
  }

  // 4. 将时间和日期放在卡片内，电量放在屏幕右上角
  lv_obj_align(time, LV_ALIGN_CENTER, 0, -21);
  lv_obj_align(date, LV_ALIGN_CENTER, 0, 29);
  lv_obj_align(battery, LV_ALIGN_TOP_RIGHT, -44, 40);
  return page;
}

lv_obj_t *createFeaturePage(lv_indev_t *touch) {
  // 1. 定义两列三行的网格尺寸和按钮文字
  constexpr static int32_t tColumns[] = {176, 176, LV_GRID_TEMPLATE_LAST};
  constexpr static int32_t tRows[] = {82, 82, 82, LV_GRID_TEMPLATE_LAST};
  constexpr int32_t tGap = 16;
  constexpr const char *tLabels[] = {
    "Pomodoro", "Alarm",
    "Timer", "2048",
    "Woodfish", "Settings",
  };

  // 2. 创建功能页
  auto *page = createPage(touch);
  if (!page) {
    return nullptr;
  }

  // 3. 居中排列网格并设置行列间距
  lv_obj_set_grid_dsc_array(page, tColumns, tRows);
  lv_obj_set_grid_align(page, LV_GRID_ALIGN_CENTER, LV_GRID_ALIGN_CENTER);
  lv_obj_set_style_pad_column(page, tGap, 0);
  lv_obj_set_style_pad_row(page, tGap, 0);

  // 4. 逐格创建不可点击的占位按钮，居中显示文字
  int32_t index = 0;
  for (const auto *text : tLabels) {
    auto *button = lv_button_create(page);
    if (!button) {
      lv_obj_delete(page);
      return nullptr;
    }

    styleSurface(button, tButtonColor, 24);
    lv_obj_remove_flag(button, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_grid_cell(button, LV_GRID_ALIGN_STRETCH, index % 2, 1,
                         LV_GRID_ALIGN_STRETCH, index / 2, 1);

    auto *label = createLabel(button, text, &lv_font_montserrat_20, tTextColor);
    if (!label) {
      lv_obj_delete(page);
      return nullptr;
    }
    lv_obj_center(label);
    ++index;
  }
  return page;
}

void deletePages() {
  for (auto *&page : pages) {
    if (page) {
      lv_obj_delete(page);
      page = nullptr;
    }
  }
}

esp_err_t startUiLocked(lv_display_t *display, lv_indev_t *touch) {
  // 1. 防止重复创建页面
  if (pages[0]) {
    return ESP_ERR_INVALID_STATE;
  }

  // 2. 记录默认显示设备和原页面，临时切到目标显示设备
  auto *previous_default = lv_display_get_default();
  auto *previous_screen = lv_display_get_screen_active(display);
  lv_display_set_default(display);

  // 3. 创建两页并恢复默认显示设备，失败时清理页面
  pages[0] = createClockPage(touch);
  pages[1] = createFeaturePage(touch);
  lv_display_set_default(previous_default);
  if (!pages[0] || !pages[1]) {
    deletePages();
    return ESP_ERR_NO_MEM;
  }

  // 4. 加载时钟页并立即刷新首帧
  lv_screen_load(pages[0]);
  lv_refr_now(display);

  // 5. 设置亮度后开屏，开屏失败则恢复原页面并清理新页面
  setDisplayBrightness(tStartupBrightnessPercent);
  const auto result = setDisplayPower(true);
  if (result != ESP_OK) {
    lv_screen_load(previous_screen);
    deletePages();
  }
  return result;
}

}

esp_err_t ui_init() {
  // 1. 检查显示和触摸句柄是否就绪
  const auto &handles = getDisplayHandles();
  if (!handles.display || !handles.touch) {
    return ESP_ERR_INVALID_STATE;
  }

  // 2. 等待获取 LVGL 锁
  const auto lock_result = esp_lv_adapter_lock(-1);
  if (lock_result != ESP_OK) {
    return lock_result;
  }

  // 3. 持锁创建首屏，返回前统一解锁
  const auto result = startUiLocked(handles.display, handles.touch);
  esp_lv_adapter_unlock();
  return result;
}

}
