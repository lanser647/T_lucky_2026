#include "ui/pages/boot_page.hpp"

#include <cmath>

#include "modules/display/display.hpp"
#include "modules/log/log.hpp"
#include "ui/assets/fonts/ui_fonts.h"
#include "ui/page_widgets.hpp"

namespace t_lucky {
namespace {

constexpr const char *tTag = "TL:Boot";
constexpr int32_t tTotalMs = 2200;
constexpr int32_t tFadeOutStartMs = 1800;
constexpr float tTwoPi = 6.28318530718f;

struct BootView {
  lv_obj_t *screen;
  lv_obj_t *title;
  lv_obj_t *subtitle;
  lv_obj_t *version;
  lv_obj_t *dots[3];
  void (*on_complete)();
};

BootView view{};

int32_t easeInProgress(int32_t elapsed_ms, int32_t start_ms, int32_t end_ms) {
  if (elapsed_ms <= start_ms) return 0;
  if (elapsed_ms >= end_ms) return 255;
  const int32_t span = end_ms - start_ms;
  const int32_t remain = end_ms - elapsed_ms;
  return 255 - (255 * remain * remain) / (span * span);
}

void onDeleted(lv_event_t *) {
  lv_anim_delete(&view, nullptr);
  view = {};
}

void onStep(void *, int32_t elapsed_ms) {
  // 1. 1800–2200 ms 统一淡出到纯黑
  const int32_t out = elapsed_ms <= tFadeOutStartMs
                          ? 255
                          : (255 * (tTotalMs - elapsed_ms)) / (tTotalMs - tFadeOutStartMs);

  // 2. 主标题 300–800 ms 渐显并轻微上浮
  const int32_t title_p = easeInProgress(elapsed_ms, 300, 800);
  lv_obj_set_style_text_opa(view.title, static_cast<lv_opa_t>((title_p * out) / 255), 0);
  lv_obj_set_style_translate_y(view.title, (8 * (255 - title_p)) / 255, 0);

  // 3. 副标题与版本行 800–1800 ms 错峰渐显
  const int32_t sub_p = easeInProgress(elapsed_ms, 800, 1450);
  const int32_t ver_p = easeInProgress(elapsed_ms, 1050, 1800);
  lv_obj_set_style_text_opa(view.subtitle, static_cast<lv_opa_t>((sub_p * out) / 255), 0);
  lv_obj_set_style_text_opa(view.version, static_cast<lv_opa_t>((ver_p * out) / 255), 0);

  // 4. 底部三圆点 500–1600 ms 依次错峰浮动与呼吸
  for (int i = 0; i < 3; ++i) {
    const int32_t start = 500 + i * 160;
    const int32_t dot_in = easeInProgress(elapsed_ms, start, start + 240);
    if (!dot_in) {
      lv_obj_set_style_bg_opa(view.dots[i], LV_OPA_TRANSP, 0);
      lv_obj_set_style_translate_y(view.dots[i], 0, 0);
      continue;
    }
    const float wave = std::sin(static_cast<float>(elapsed_ms - start) * tTwoPi / 900.0f);
    const int32_t breath = static_cast<int32_t>(145.0f + 110.0f * (0.5f + 0.5f * wave));
    const int32_t opa = (breath * dot_in / 255) * out / 255;
    lv_obj_set_style_bg_opa(view.dots[i], static_cast<lv_opa_t>(opa), 0);
    lv_obj_set_style_translate_y(view.dots[i], static_cast<int32_t>(-5.0f * wave), 0);
  }
}

void onCompleted(lv_anim_t *) {
  // 1. 先加载下一页面，再销毁开机页避免闪烁
  auto *callback = view.on_complete;
  auto *screen = view.screen;
  view.on_complete = nullptr;
  TL_LOGI("Boot animation completed");
  if (callback) {
    callback();
  }
  if (screen) {
    lv_obj_delete(screen);
  }
}

}

lv_obj_t *BootPage::create(void (*on_complete)()) {
  // 1. 在目标显示器创建纯黑独立屏
  if (view.screen) {
    return nullptr;
  }
  auto *previous = lv_display_get_default();
  lv_display_set_default(getDisplayHandles().display);
  auto *screen = lv_obj_create(nullptr);
  lv_display_set_default(previous);
  if (!screen) {
    return nullptr;
  }
  styleSurface(screen, 0x000000, 0);
  lv_obj_add_flag(screen, LV_OBJ_FLAG_PRESS_LOCK);
  if (!lv_obj_add_event_cb(screen, onDeleted, LV_EVENT_DELETE, nullptr)) {
    lv_obj_delete(screen);
    return nullptr;
  }
  view.screen = screen;
  view.on_complete = on_complete;

  // 2. 创建居中文本与三圆点，初始完全透明等待动画推进
  view.title = createLabel(screen, "生日快乐~", &ui_zh_28, 0xFFF7F5);
  view.subtitle = createLabel(screen, "An ESP32-S3 gift for Jingjing", &lv_font_montserrat_18, 0xF2B8C6);
  view.version = createLabel(screen, "T_lucky v1.0 " LV_SYMBOL_BULLET " 2026.12.29",
                             &lv_font_montserrat_14, 0xA89A9E);
  if (!view.title || !view.subtitle || !view.version) {
    lv_obj_delete(screen);
    return nullptr;
  }
  lv_obj_align(view.title, LV_ALIGN_CENTER, 0, -46);
  lv_obj_align(view.subtitle, LV_ALIGN_CENTER, 0, 6);
  lv_obj_align(view.version, LV_ALIGN_CENTER, 0, 44);
  lv_obj_set_style_text_opa(view.title, LV_OPA_TRANSP, 0);
  lv_obj_set_style_text_opa(view.subtitle, LV_OPA_TRANSP, 0);
  lv_obj_set_style_text_opa(view.version, LV_OPA_TRANSP, 0);

  constexpr uint32_t tDotColors[3] = {0xFFF7F5, 0xFFF7F5, 0xED3035};
  for (int i = 0; i < 3; ++i) {
    auto *dot = view.dots[i] = lv_obj_create(screen);
    if (!dot) {
      lv_obj_delete(screen);
      return nullptr;
    }
    styleSurface(dot, tDotColors[i], LV_RADIUS_CIRCLE);
    lv_obj_set_size(dot, 10, 10);
    lv_obj_remove_flag(dot, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_opa(dot, LV_OPA_TRANSP, 0);
    lv_obj_align(dot, LV_ALIGN_CENTER, (i - 1) * 24, 112);
  }

  // 3. 启动 2.2 s 非阻塞主时间轴动画（绑定 &view，避免 lv_screen_load 清除 screen 动画）
  lv_anim_t anim;
  lv_anim_init(&anim);
  lv_anim_set_var(&anim, &view);
  lv_anim_set_exec_cb(&anim, onStep);
  lv_anim_set_completed_cb(&anim, onCompleted);
  lv_anim_set_values(&anim, 0, tTotalMs);
  lv_anim_set_duration(&anim, tTotalMs);
  lv_anim_set_path_cb(&anim, lv_anim_path_linear);
  lv_anim_start(&anim);
  TL_LOGI("Boot animation started");
  return screen;
}

bool BootPage::isActive() {
  return view.screen && lv_display_get_screen_active(getDisplayHandles().display) == view.screen;
}

}
