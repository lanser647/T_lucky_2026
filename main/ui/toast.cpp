#include "ui/toast.hpp"

#include "modules/display/display.hpp"
#include "ui/assets/fonts/ui_fonts.h"
#include "ui/page_widgets.hpp"

namespace t_lucky {
namespace {

constexpr uint8_t tPillBgOpa = 224;
constexpr int32_t tPillY = 28;
constexpr int32_t tEnterMs = 180;
constexpr int32_t tHoldEndMs = 1380;
constexpr int32_t tTotalMs = 1680;

lv_obj_t *pill = nullptr;

void onDeleted(lv_event_t *) {
  pill = nullptr;
}

void onStep(void *object, int32_t elapsed_ms) {
  auto *box = static_cast<lv_obj_t *>(object);
  auto *label = lv_obj_get_child(box, 0);
  int32_t dy = 0;
  uint32_t alpha = 255;

  // 1. 按入场、停留、退场三段计算位移与透明度
  if (elapsed_ms < tEnterMs) {
    const int32_t remain = tEnterMs - elapsed_ms;
    const int32_t ease = 255 - (255 * remain * remain) / (tEnterMs * tEnterMs);
    alpha = static_cast<uint32_t>(ease);
    dy = -(12 * (255 - ease)) / 255;
  } else if (elapsed_ms > tHoldEndMs) {
    const int32_t fade = elapsed_ms - tHoldEndMs;
    const int32_t span = tTotalMs - tHoldEndMs;
    alpha = static_cast<uint32_t>((255 * (span - fade)) / span);
    dy = -(10 * fade) / span;
  }

  // 2. 直接更新背景与文字透明度，避免额外图层缓冲
  lv_obj_set_style_translate_y(box, dy, 0);
  lv_obj_set_style_bg_opa(box, static_cast<lv_opa_t>((tPillBgOpa * alpha) / 255), 0);
  if (label) {
    lv_obj_set_style_text_opa(label, static_cast<lv_opa_t>(alpha), 0);
  }
}

void onCompleted(lv_anim_t *anim) {
  auto *box = static_cast<lv_obj_t *>(anim->var);
  if (box && box == pill) {
    lv_obj_delete(box);
  }
}

}

void Toast::show(const char *text) {
  // 1. 忽略空文案，取消并销毁上一条提示
  auto *display = getDisplayHandles().display;
  if (!display || !text || !text[0]) {
    return;
  }
  if (pill) {
    lv_anim_delete(pill, nullptr);
    lv_obj_delete(pill);
  }

  // 2. 在顶层创建穿透胶囊，不拦截触摸和手势
  pill = lv_obj_create(lv_display_get_layer_top(display));
  if (!pill) {
    return;
  }
  styleSurface(pill, currentTheme().pill_bg, 25);
  lv_obj_set_size(pill, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  lv_obj_set_style_pad_hor(pill, 28, 0);
  lv_obj_set_style_pad_ver(pill, 13, 0);
  lv_obj_set_style_bg_opa(pill, LV_OPA_TRANSP, 0);
  lv_obj_remove_flag(pill, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_remove_flag(pill, LV_OBJ_FLAG_GESTURE_BUBBLE);
  lv_obj_align(pill, LV_ALIGN_TOP_MID, 0, tPillY);

  auto *label = lv_label_create(pill);
  if (!label || !lv_obj_add_event_cb(pill, onDeleted, LV_EVENT_DELETE, nullptr)) {
    lv_obj_delete(pill);
    return;
  }
  lv_label_set_text(label, text);
  lv_obj_set_style_text_font(label, &ui_zh_20, 0);
  lv_obj_set_style_text_color(label, lv_color_white(), 0);
  lv_obj_set_style_text_opa(label, LV_OPA_TRANSP, 0);
  lv_obj_center(label);

  // 3. 启动上浮渐显、停留、轻浮渐隐动画，结束后自动销毁
  lv_anim_t anim;
  lv_anim_init(&anim);
  lv_anim_set_var(&anim, pill);
  lv_anim_set_exec_cb(&anim, onStep);
  lv_anim_set_completed_cb(&anim, onCompleted);
  lv_anim_set_values(&anim, 0, tTotalMs);
  lv_anim_set_duration(&anim, tTotalMs);
  lv_anim_set_path_cb(&anim, lv_anim_path_linear);
  lv_anim_start(&anim);
}

}
