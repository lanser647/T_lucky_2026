// Adapted from Desk Buddy WoodenFishApp and MalletKnockController,
// Copyright 2026 Wulu, Apache-2.0. Modified 2026-12-23 for T_lucky_2026,
// square layout, PSRAM-backed snapshots and page cleanup.
#include "ui/pages/wooden_fish_page.hpp"

#include <array>

#include "apps/wooden_fish/mallet_motion.hpp"
#include "apps/wooden_fish/wooden_fish_app.hpp"
#include "esp_heap_caps.h"
#include "modules/log/log.hpp"
#include "src/misc/cache/instance/lv_image_cache.h"
#include "ui/assets/fonts/ui_fonts.h"
#include "ui/assets/images/woodfish_art.h"
#include "ui/page_widgets.hpp"
#include "ui/system_controls.hpp"

namespace t_lucky {
namespace {

constexpr const char *tTag = "TL:WoodFish";
constexpr int32_t tFishX = 107;
constexpr int32_t tFishY = 47;
constexpr int32_t tMalletX = 218;
constexpr int32_t tMalletY = 3;
constexpr int32_t tBoxX = 220;
constexpr int32_t tBoxY = 6;
constexpr int32_t tBoxWidth = 142;
constexpr int32_t tBoxHeight = 90;
constexpr uint32_t tFloatMs = 620;

struct FishView {
  lv_obj_t *screen;
  lv_obj_t *session;
  lv_obj_t *total;
  lv_obj_t *sound;
  lv_obj_t *mode;
  lv_obj_t *floating;
  lv_obj_t *mallet;
  lv_timer_t *timer;
  MalletMotion motion;
  uint32_t last_ms;
  size_t frame_index;
  std::array<lv_draw_buf_t, MalletMotion::tFrameCount> frames;
  uint8_t *pixels;
};

FishView view{};

void clearMalletFrames() {
  // 1. 解除图像引用，再移除解码缓存。描述符由页面持有，像素来自同一块 PSRAM。
  if (!view.pixels) {
    return;
  }
  lv_image_set_src(view.mallet, nullptr);
  for (auto &frame : view.frames) {
    if (frame.data) {
      lv_image_cache_drop(&frame);
      frame = {};
    }
  }

  // 2. lv_draw_buf_init 借用外部存储，不能逐帧调用 lv_draw_buf_destroy
  heap_caps_free(view.pixels);
  view.pixels = nullptr;
}

void onDeleted(lv_event_t *) {
  // 1. LV_EVENT_DELETE 先于子控件销毁，先停止所有访问页面的回调
  if (view.timer) {
    lv_timer_delete(view.timer);
  }
  if (view.floating) {
    lv_anim_delete(view.floating, nullptr);
  }

  // 2. 释放快照，清空所有借用指针并提交会话数据
  clearMalletFrames();
  view = {};
  WoodenFishApp::close();
}

lv_obj_t *createImage(lv_obj_t *parent, const lv_image_dsc_t &image, int32_t x, int32_t y) {
  auto *object = lv_image_create(parent);
  if (object) {
    lv_image_set_src(object, &image);
    lv_obj_set_pos(object, x, y);
    lv_obj_remove_flag(object, LV_OBJ_FLAG_CLICKABLE);
  }
  return object;
}

bool buildMalletFrames(lv_obj_t *box) {
  // 1. 按当前 LVGL 步长和对齐计算，每帧含木鱼局部与同色背景
  constexpr auto tFormat = LV_COLOR_FORMAT_RGB565;
  const auto stride = lv_draw_buf_width_to_stride(tBoxWidth, tFormat);
  const auto frame_bytes = stride * tBoxHeight;
  const auto pitch = (frame_bytes + LV_DRAW_BUF_ALIGN - 1) / LV_DRAW_BUF_ALIGN * LV_DRAW_BUF_ALIGN;
  const size_t bytes = pitch * view.frames.size();
  view.pixels = static_cast<uint8_t *>(heap_caps_aligned_alloc(
      LV_DRAW_BUF_ALIGN, bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  if (!view.pixels) {
    return false;
  }

  // 2. 全部快照完成前一直显示原图，任一帧失败由调用方统一回收
  lv_obj_update_layout(box);
  for (size_t i = 0; i < view.frames.size(); ++i) {
    auto &frame = view.frames[i];
    lv_image_set_rotation(view.mallet, -static_cast<int32_t>(i) * MalletMotion::tFrameStep);
    if (lv_draw_buf_init(&frame, tBoxWidth, tBoxHeight, tFormat, stride,
                         view.pixels + i * pitch, frame_bytes) != LV_RESULT_OK ||
        lv_snapshot_take_to_draw_buf(box, tFormat, &frame) != LV_RESULT_OK) {
      return false;
    }
  }
  TL_LOGI("Mallet frames ready, PSRAM=%zu B stride=%u", bytes, unsigned(stride));
  return true;
}

bool createMallet(lv_obj_t *stage) {
  // 1. 局部画布与舞台共用背景和木鱼原点，透明区域也能准确重合
  auto *box = lv_obj_create(stage);
  if (!box) {
    return false;
  }
  styleSurface(box, currentTheme().bg, 0);
  lv_obj_remove_flag(box, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_pos(box, tBoxX, tBoxY);
  lv_obj_set_size(box, tBoxWidth, tBoxHeight);
  auto *background = createImage(box, db_art_woodfish_lg, tFishX - tBoxX, tFishY - tBoxY);
  view.mallet = createImage(box, db_art_mallet_lg, tMalletX - tBoxX, tMalletY - tBoxY);
  if (!background || !view.mallet) {
    return false;
  }
  lv_image_set_pivot(view.mallet, 123, 13);

  // 2. 缓存完整才改用帧图，否则恢复原图直接旋转
  const bool cached = buildMalletFrames(box);
  lv_image_set_rotation(view.mallet, 0);
  if (cached) {
    lv_obj_delete(background);
    lv_obj_set_pos(view.mallet, 0, 0);
    lv_image_set_src(view.mallet, &view.frames[0]);
  } else {
    clearMalletFrames();
    lv_image_set_src(view.mallet, &db_art_mallet_lg);
    TL_LOGW("Mallet snapshots unavailable, using live rotation");
  }
  return true;
}

void applyMalletAngle() {
  if (!view.pixels) {
    lv_image_set_rotation(view.mallet, view.motion.angle());
    return;
  }
  const auto index = view.motion.frameIndex();
  if (index != view.frame_index) {
    view.frame_index = index;
    lv_image_set_src(view.mallet, &view.frames[index]);
  }
}

void onMalletTimer(lv_timer_t *timer) {
  // 1. 覆盖期间直接归位，不在后台逐帧旋转
  if (!pageVisible()) {
    view.motion = {};
    applyMalletAngle();
    lv_timer_pause(timer);
    return;
  }

  // 2. 按实际帧间隔推进，只刷新发生变化的角度或帧
  const auto elapsed_ms = lv_tick_elaps(view.last_ms);
  view.last_ms = lv_tick_get();
  if (view.motion.step(elapsed_ms)) {
    applyMalletAngle();
  }

  // 3. 回到原位后停止周期检查
  if (!view.motion.isActive()) {
    lv_timer_pause(timer);
  }
}

void onFloatStep(void *object, int32_t value) {
  auto *label = static_cast<lv_obj_t *>(object);
  lv_obj_set_style_translate_y(label, -20 * value / 255, 0);
  lv_obj_set_style_text_opa(label, static_cast<lv_opa_t>(value < 128 ? 255 : (255 - value) * 2), 0);
}

void onFishPressed(lv_event_t *) {
  WoodenFishApp::handleKnock();
}

void onSoundClicked(lv_event_t *) {
  WoodenFishApp::toggleSound();
}

void onModeClicked(lv_event_t *) {
  WoodenFishApp::nextMode();
}

void onClearClicked(lv_event_t *) {
  WoodenFishApp::clearSession();
}

lv_obj_t *createStat(const char *title, int32_t x, uint32_t color) {
  // 1. 统计卡片不响应敲击
  auto *card = lv_obj_create(view.screen);
  if (!card) {
    return nullptr;
  }
  const auto &theme = currentTheme();
  styleSurface(card, theme.card, 20);
  lv_obj_set_pos(card, x, 88);
  lv_obj_set_size(card, 210, 74);
  lv_obj_add_flag(card, LV_OBJ_FLAG_PRESS_LOCK);

  // 2. 标题和最多十位数字分行放置
  auto *label = createLabel(card, title, &ui_zh_20, theme.accent_soft);
  auto *value = createLabel(card, "0", &lv_font_montserrat_28, color);
  if (!label || !value) {
    return nullptr;
  }
  lv_obj_set_pos(label, 16, 8);
  lv_obj_align(value, LV_ALIGN_BOTTOM_RIGHT, -16, -6);
  return value;
}

bool createStage() {
  // 1. 只有舞台接收按下事件，按住不重复，拖离不转交其他控件
  auto *stage = lv_obj_create(view.screen);
  if (!stage) {
    return false;
  }
  const auto &theme = currentTheme();
  styleSurface(stage, theme.bg, 0);
  lv_obj_set_pos(stage, 18, 166);
  lv_obj_set_size(stage, 444, 226);
  lv_obj_add_flag(stage, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_flag(stage, LV_OBJ_FLAG_PRESS_LOCK);
  if (!lv_obj_add_event_cb(stage, onFishPressed, LV_EVENT_PRESSED, nullptr) ||
      !createImage(stage, db_art_woodfish_lg, tFishX, tFishY) || !createMallet(stage)) {
    return false;
  }

  // 2. 复用一个上浮标签和一个默认暂停的木槌定时器
  view.floating = createLabel(stage, "", &ui_zh_20, theme.wood);
  if (!view.floating) {
    return false;
  }
  lv_obj_set_style_text_opa(view.floating, LV_OPA_TRANSP, 0);
  lv_obj_align(view.floating, LV_ALIGN_TOP_MID, -104, 24);
  lv_obj_remove_flag(view.floating, LV_OBJ_FLAG_CLICKABLE);
  view.timer = lv_timer_create(onMalletTimer, MalletMotion::tTickMs, nullptr);
  if (!view.timer) {
    return false;
  }
  lv_timer_pause(view.timer);
  return true;
}

bool createControls() {
  // 1. 顶部音效开关和两张统计卡
  const auto &theme = currentTheme();
  view.sound = createAction(view.screen, "", 100, 48, onSoundClicked);
  view.session = createStat("本次敲击", 24, theme.wood);
  view.total = createStat("累计敲击", 246, theme.accent_soft);
  if (!view.sound || !view.session || !view.total) {
    return false;
  }
  lv_obj_set_pos(view.sound, 356, 24);

  // 2. 底部模式切换和清空本次
  view.mode = createAction(view.screen, "", 264, 58, onModeClicked);
  auto *clear = createAction(view.screen, "清空本次", 156, 58, onClearClicked);
  if (!view.mode || !clear) {
    return false;
  }
  lv_obj_set_pos(view.mode, 24, 398);
  lv_obj_set_pos(clear, 300, 398);
  lv_obj_set_style_bg_color(clear, lv_color_hex(theme.card), 0);
  return true;
}

}

lv_obj_t *WoodenFishPage::create() {
  // 1. 创建完整控件树前保留六宫格
  if (view.screen) {
    return nullptr;
  }
  view.screen = createAppScreen("电子木鱼", onDeleted);
  if (!view.screen) {
    return nullptr;
  }

  // 2. 创建失败同样触发 onDeleted，释放部分资源
  if (!createControls() || !createStage()) {
    lv_obj_delete(view.screen);
    return nullptr;
  }
  return view.screen;
}

void WoodenFishPage::showCounts(uint32_t session, uint32_t total) {
  lv_label_set_text_fmt(view.session, "%lu", static_cast<unsigned long>(session));
  lv_label_set_text_fmt(view.total, "%lu", static_cast<unsigned long>(total));
}

void WoodenFishPage::showMode(uint8_t mode) {
  static constexpr const char *tMessages[] = {"好运 +1", "夜安 +1", "焦虑 -1", "烦恼 -1"};
  lv_label_set_text_static(view.floating, tMessages[mode]);
  lv_label_set_text_fmt(lv_obj_get_child(view.mode, 0), "模式：%s", tMessages[mode]);
}

void WoodenFishPage::showSound(bool enabled) {
  lv_label_set_text_static(lv_obj_get_child(view.sound, 0), enabled ? "音效开" : "已静音");
}

void WoodenFishPage::animateKnock() {
  // 1. 静止时立即下击，连敲沿用运动时钟
  if (view.motion.trigger()) {
    applyMalletAngle();
    view.last_ms = lv_tick_get();
    lv_timer_reset(view.timer);
    lv_timer_resume(view.timer);
  }

  // 2. 重用同一个文本对象，取消上次未完成的上浮
  lv_anim_delete(view.floating, onFloatStep);
  lv_anim_t rise;
  lv_anim_init(&rise);
  lv_anim_set_var(&rise, view.floating);
  lv_anim_set_exec_cb(&rise, onFloatStep);
  lv_anim_set_values(&rise, 0, 255);
  lv_anim_set_duration(&rise, tFloatMs);
  lv_anim_set_path_cb(&rise, lv_anim_path_ease_out);
  lv_anim_start(&rise);
}

}
