#include "ui/pages/blessing_page.hpp"

#include "modules/display/display.hpp"
#include "modules/log/log.hpp"
#include "ui/assets/fonts/ui_fonts.h"
#include "ui/page_widgets.hpp"
#include "ui/ui.hpp"

namespace t_lucky {
namespace {

constexpr const char *tTag = "TL:Blessing";
constexpr const char *tTitle = "For 静静：";
constexpr const char *tParagraphs[] = {
  "　　重要的事情放开头，生日快乐~",
  "　　转眼已经认识两年多辣，很幸运这两年有静陪着，十分感谢静安慰俺的每一次emo不开心，静真的是个心思超级细腻又特别努力的小姑娘。",
  "　　也很荣幸从考研到现在研究生生涯过半，一路见证了静静的不断成长，希望后面我们能继续一起努力加油，不断刷新最好的自己。请多指教啦~",
  "　　最后祝静静在新的一岁，天天开心，幸运顺遂，认真吃饭，好好睡觉，每一个夜班都平平安安，每一次努力都得偿所愿。",
};
constexpr const char *tSignature = "来自你的超级无敌好朋友，奇奇";

constexpr int tItemCount = 6;
constexpr int32_t tStartDelayMs = 120;
constexpr int32_t tStaggerMs = 400;
constexpr int32_t tItemFadeMs = 450;
constexpr int32_t tTotalAnimMs = tStartDelayMs + (tItemCount - 1) * tStaggerMs + tItemFadeMs;

struct BlessingView {
  lv_obj_t *screen;
  lv_obj_t *items[tItemCount];
};

BlessingView view{};

void onDeleted(lv_event_t *) {
  lv_anim_delete(&view, nullptr);
  view = {};
}

void onCloseClicked(lv_event_t *) {
  BlessingPage::close();
}

void onStep(void *, int32_t elapsed_ms) {
  for (int i = 0; i < tItemCount; ++i) {
    const int32_t start = tStartDelayMs + i * tStaggerMs;
    int32_t progress = 0;
    if (elapsed_ms >= start + tItemFadeMs) {
      progress = 255;
    } else if (elapsed_ms > start) {
      const int32_t remain = start + tItemFadeMs - elapsed_ms;
      progress = 255 - (255 * remain * remain) / (tItemFadeMs * tItemFadeMs);
    }
    lv_obj_set_style_text_opa(view.items[i], static_cast<lv_opa_t>(progress), 0);
    lv_obj_set_style_translate_y(view.items[i], (14 * (255 - progress)) / 255, 0);
  }
}

lv_obj_t *createTextItem(lv_obj_t *parent, const char *text, const lv_font_t *font,
                         uint32_t color, lv_text_align_t align) {
  auto *label = createLabel(parent, text, font, color);
  if (!label) {
    return nullptr;
  }
  lv_obj_set_width(label, 408);
  lv_label_set_long_mode(label, LV_LABEL_LONG_WRAP);
  lv_obj_set_style_text_line_space(label, 11, 0);
  lv_obj_set_style_text_align(label, align, 0);
  lv_obj_set_style_text_opa(label, LV_OPA_TRANSP, 0);
  lv_obj_set_style_translate_y(label, 14, 0);
  return label;
}

}

bool BlessingPage::open() {
  // 1. 创建纯黑独立屏并绑定销毁清理
  if (view.screen) {
    return false;
  }
  auto *previous = lv_display_get_default();
  lv_display_set_default(getDisplayHandles().display);
  auto *screen = lv_obj_create(nullptr);
  lv_display_set_default(previous);
  if (!screen) {
    return false;
  }
  styleSurface(screen, 0x000000, 0);
  lv_obj_add_flag(screen, LV_OBJ_FLAG_PRESS_LOCK);
  if (!lv_obj_add_event_cb(screen, onDeleted, LV_EVENT_DELETE, nullptr)) {
    lv_obj_delete(screen);
    return false;
  }
  view.screen = screen;

  // 2. 创建正文纵向滚动区，预留顶部退出区和底部留白
  auto *body = lv_obj_create(screen);
  if (!body) {
    lv_obj_delete(screen);
    return false;
  }
  styleSurface(body, 0x000000, 0);
  lv_obj_set_pos(body, 0, 68);
  lv_obj_set_size(body, 480, 412);
  lv_obj_add_flag(body, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_flag(body, LV_OBJ_FLAG_SCROLL_MOMENTUM);
  lv_obj_add_flag(body, LV_OBJ_FLAG_SCROLL_ELASTIC);
  lv_obj_set_scroll_dir(body, LV_DIR_VER);
  lv_obj_set_scrollbar_mode(body, LV_SCROLLBAR_MODE_ACTIVE);
  lv_obj_set_style_bg_color(body, lv_color_hex(0x5A3D45), LV_PART_SCROLLBAR);
  lv_obj_set_style_bg_opa(body, LV_OPA_70, LV_PART_SCROLLBAR);
  lv_obj_set_style_width(body, 3, LV_PART_SCROLLBAR);
  lv_obj_set_flex_flow(body, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_left(body, 36, 0);
  lv_obj_set_style_pad_right(body, 36, 0);
  lv_obj_set_style_pad_top(body, 8, 0);
  lv_obj_set_style_pad_bottom(body, 56, 0);
  lv_obj_set_style_pad_row(body, 20, 0);

  // 3. 逐段创建标题、正文与署名
  view.items[0] = createTextItem(body, tTitle, &ui_zh_28, 0xF2B8C6, LV_TEXT_ALIGN_LEFT);
  for (int i = 0; i < 4; ++i) {
    view.items[i + 1] = createTextItem(body, tParagraphs[i], &ui_zh_20, 0xF5ECEA, LV_TEXT_ALIGN_LEFT);
  }
  view.items[5] = createTextItem(body, tSignature, &ui_zh_20, 0xD8A8B4, LV_TEXT_ALIGN_RIGHT);
  for (auto *item : view.items) {
    if (!item) {
      lv_obj_delete(screen);
      return false;
    }
  }
  lv_obj_set_style_pad_top(view.items[5], 8, 0);

  // 4. 创建右上角固定白色退出按钮，热区 56 × 56 px，不遮挡滚动区
  auto *close = lv_button_create(screen);
  if (!close) {
    lv_obj_delete(screen);
    return false;
  }
  styleSurface(close, 0x000000, 28);
  lv_obj_set_size(close, 56, 56);
  lv_obj_set_pos(close, 412, 10);
  lv_obj_set_style_bg_color(close, lv_color_hex(0x241A1D), LV_STATE_PRESSED);
  auto *mark = createLabel(close, "×", &ui_zh_28, 0xFFFFFF);
  if (!mark || !bindButtonClick(close, onCloseClicked)) {
    lv_obj_delete(screen);
    return false;
  }
  lv_obj_center(mark);

  // 5. 加载页面并启动逐段淡入上移动画，不阻塞触摸和退出
  lv_screen_load(screen);
  lv_anim_t anim;
  lv_anim_init(&anim);
  lv_anim_set_var(&anim, &view);
  lv_anim_set_exec_cb(&anim, onStep);
  lv_anim_set_values(&anim, 0, tTotalAnimMs);
  lv_anim_set_duration(&anim, tTotalAnimMs);
  lv_anim_set_path_cb(&anim, lv_anim_path_linear);
  lv_anim_start(&anim);
  TL_LOGI("Blessing page opened");
  return true;
}

bool BlessingPage::isActive() {
  return view.screen && lv_display_get_screen_active(getDisplayHandles().display) == view.screen;
}

void BlessingPage::close() {
  auto *screen = view.screen;
  if (!screen) {
    return;
  }
  showClockPage();
  lv_obj_delete(screen);
  TL_LOGI("Blessing page closed");
}

}
