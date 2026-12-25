#include "ui/pages/time_sync_page.hpp"

#include <cstdio>

#include "modules/log/log.hpp"
#include "modules/time_sync/time_sync_service.hpp"
#include "ui/assets/fonts/ui_fonts.h"
#include "ui/page_widgets.hpp"
#include "ui/toast.hpp"
#include "ui/ui.hpp"

namespace t_lucky {
namespace {

using State = TimeSyncState;
constexpr const char *tTag = "TL:UI";
constexpr uint32_t tPollMs = 150;
constexpr uint32_t tSuccessMs = 1200;

// 仅 LVGL 线程读写，覆盖层销毁时整组清空。
struct SyncView {
  lv_obj_t *layer;
  lv_obj_t *back;
  lv_obj_t *instructions;
  lv_obj_t *prompt;
  lv_obj_t *qr;
  lv_obj_t *result;
  lv_obj_t *message;
  lv_obj_t *retry;
  lv_timer_t *timer;
  void (*on_items_updated)();
  State displayed;
  uint32_t success_ms;
  uint32_t seen_time_seq;
  uint32_t seen_items_seq;
  bool leaving;
  bool home;
};

SyncView view{};

void onBackClicked(lv_event_t *) {
  TL_LOGI("Back pressed, state=%s", stateName(view.displayed));
  TimeSyncPage::leave(false);
}

void onRetryClicked(lv_event_t *) {
  if (!view.leaving) {
    view.displayed = State::Idle;
    lv_obj_add_flag(view.retry, LV_OBJ_FLAG_HIDDEN);
    TimeSyncService::instance().start();
  }
}

void onLayerDeleted(lv_event_t *) {
  // 1. 即使父页面提前销毁，也先撤销轮询和未提交的会话
  if (view.timer) {
    lv_timer_delete(view.timer);
    TimeSyncService::instance().cancel();
  }

  // 2. 后台任务从未借用这些控件
  view = {};
}

bool createInstructions() {
  // 1. 等待网络就绪期间隐藏整组入网信息
  auto *panel = lv_obj_create(view.layer);
  if (!panel) {
    return false;
  }
  const auto &theme = currentTheme();
  view.instructions = panel;
  styleSurface(panel, theme.bg, 0);
  lv_obj_set_size(panel, 480, 400);
  lv_obj_set_pos(panel, 0, 80);
  lv_obj_add_flag(panel, LV_OBJ_FLAG_HIDDEN);

  // 2. 预留 4 个模块的纯白静区，30 字节开放热点载荷为版本 3，29 × 6 像素
  auto *frame = lv_obj_create(panel);
  if (!frame) {
    return false;
  }
  styleSurface(frame, 0xFFFFFF, 0);
  lv_obj_set_size(frame, 222, 222);
  lv_obj_align(frame, LV_ALIGN_CENTER, 0, -53);
  view.qr = lv_qrcode_create(frame);
  if (view.qr) {
    lv_qrcode_set_size(view.qr, 174);
    lv_qrcode_set_dark_color(view.qr, lv_color_black());
    lv_qrcode_set_light_color(view.qr, lv_color_white());
    lv_obj_center(view.qr);
  }

  // 3. 保留手动加入和手动打开网页的路径
  view.prompt = createLabel(panel, "扫码连接热点", &ui_zh_20, theme.text);
  auto *ssid = createLabel(panel, WifiService::tApSsid, &ui_zh_20, theme.text);
  auto *hint = createLabel(panel, "在网页同步时间或编辑学习项", &ui_zh_20, theme.accent_soft);
  auto *url = createLabel(panel, "", &ui_zh_20, theme.accent_soft);
  if (!view.prompt || !ssid || !hint || !url) {
    return false;
  }
  lv_label_set_text_fmt(url, "未弹出请打开 http://%s/", WifiService::tApAddress);
  lv_obj_align(view.prompt, LV_ALIGN_CENTER, 0, -186);
  lv_obj_align(ssid, LV_ALIGN_CENTER, 0, 82);
  lv_obj_align(hint, LV_ALIGN_CENTER, 0, 120);
  lv_obj_align(url, LV_ALIGN_CENTER, 0, 156);
  return true;
}

bool createStatusCard() {
  // 1. 启动、提交和结果共用同一张卡片
  const auto &theme = currentTheme();
  view.result = lv_obj_create(view.layer);
  if (!view.result) {
    return false;
  }
  styleSurface(view.result, theme.card, 30);
  lv_obj_set_size(view.result, 384, 200);
  lv_obj_center(view.result);

  // 2. 仅失败或超时时提供重试
  view.message = createLabel(view.result, "正在启动热点", &ui_zh_20, theme.accent_soft);
  view.retry = createAction(view.result, "重新尝试", 240, 58, onRetryClicked);
  if (!view.message || !view.retry) {
    return false;
  }
  lv_obj_center(view.message);
  lv_obj_align(view.retry, LV_ALIGN_CENTER, 0, 36);
  lv_obj_add_flag(view.retry, LV_OBJ_FLAG_HIDDEN);
  return true;
}

void showQr() {
  // 1. 只在网络就绪后编码，与广播和页面共用同一名称
  char payload[sizeof("WIFI:T:nopass;S:;;") + sizeof(WifiService::tApSsid) - 1];
  const int size = std::snprintf(payload, sizeof(payload), "WIFI:T:nopass;S:%s;;", WifiService::tApSsid);

  // 2. 画布分配或编码失败时仍支持手动连接
  auto *buffer = view.qr ? lv_canvas_get_draw_buf(view.qr) : nullptr;
  if (size != int(sizeof(payload) - 1) || !buffer || buffer->header.w != 174 ||
      lv_qrcode_update(view.qr, payload, size) != LV_RESULT_OK) {
    TL_LOGW("QR failed, use manual SSID");
    if (view.qr) {
      lv_obj_add_flag(view.qr, LV_OBJ_FLAG_HIDDEN);
    }
    lv_label_set_text_static(view.prompt, "请手动连接热点");
  } else {
    TL_LOGI("QR ready, SSID=%s bytes=%d", WifiService::tApSsid, size);
    lv_obj_remove_flag(view.qr, LV_OBJ_FLAG_HIDDEN);
    lv_label_set_text_static(view.prompt, "扫码连接热点");
  }
}

void showMessage(const char *message, bool retry) {
  lv_label_set_text_static(view.message, message);
  lv_obj_align(view.message, LV_ALIGN_CENTER, 0, retry ? -40 : 0);
  lv_obj_set_flag(view.retry, LV_OBJ_FLAG_HIDDEN, !retry);
}

void displayStatus(State state) {
  // 1. 仅在状态变化时切换内容
  TL_LOGI("Showing state=%s", stateName(state));
  view.displayed = state;
  const bool waiting = state == State::Waiting;
  lv_obj_set_flag(view.instructions, LV_OBJ_FLAG_HIDDEN, !waiting);
  lv_obj_set_flag(view.result, LV_OBJ_FLAG_HIDDEN, waiting);
  lv_obj_set_flag(view.back, LV_OBJ_FLAG_HIDDEN, state == State::Success);

  // 2. 只有服务全部关闭后才会收到成功终态
  switch (state) {
    case State::Starting: showMessage("正在启动热点", false); break;
    case State::Waiting: showQr(); break;
    case State::Syncing: showMessage("正在校时", false); break;
    case State::Stopping: showMessage("正在关闭热点", false); break;
    case State::Success:
      view.success_ms = lv_tick_get();
      showMessage("设置已完成", false);
      break;
    case State::Failed: showMessage("校时失败", true); break;
    case State::Timeout: showMessage("等待超时", true); break;
    case State::CleanupFailed: showMessage("热点关闭异常，请重试", true); break;
    default: break;
  }
}

void onStatusTimer(lv_timer_t *) {
  auto &svc = TimeSyncService::instance();

  // 1. 检测校时与学习项保存事件，即时通知原页并弹 Toast
  const uint32_t time_seq = svc.timeSyncSeq();
  if (time_seq != view.seen_time_seq) {
    view.seen_time_seq = time_seq;
    refreshHome();
    Toast::show("时间已同步");
  }
  const uint32_t items_seq = svc.studyItemsSeq();
  if (items_seq != view.seen_items_seq) {
    view.seen_items_seq = items_seq;
    if (view.on_items_updated) {
      view.on_items_updated();
    }
    Toast::show("学习项目已更新");
  }

  // 2. 主动返回时等后台收尾，不在点击回调中删除按钮
  const auto state = svc.status();
  if (state == State::CleanupFailed) {
    view.leaving = false;
    view.home = false;
  }
  if (state == State::Cancelled ||
      (view.leaving && state != State::Syncing && state != State::Stopping &&
       state != State::Starting && state != State::Waiting)) {
    const bool home = view.home;
    lv_obj_delete(view.layer);
    if (home) navigateBack(true);
    return;
  }

  // 3. 刷新状态或等待完成提示结束后返回原页面
  if (state != view.displayed) {
    displayStatus(state);
  }
  if (state == State::Success && lv_tick_elaps(view.success_ms) >= tSuccessMs) {
    lv_obj_delete(view.layer);
    TL_LOGI("Portal overlay closed");
  }
}

}

bool TimeSyncPage::showingQr() {
  return view.layer && view.displayed == State::Waiting;
}

bool TimeSyncPage::leave(bool home) {
  if (!view.layer) return false;
  view.leaving = true;
  view.home |= home;
  TimeSyncService::instance().cancel();
  return true;
}

bool TimeSyncPage::open(lv_obj_t *parent, void (*on_items_updated)()) {
  // 1. 创建覆盖层，阻止触摸落入下层页面
  if (view.layer || !parent) {
    return false;
  }
  view.layer = lv_obj_create(parent);
  if (!view.layer) {
    return false;
  }
  const auto &theme = currentTheme();
  styleSurface(view.layer, theme.bg, 0);
  lv_obj_set_size(view.layer, 480, 480);
  lv_obj_add_flag(view.layer, LV_OBJ_FLAG_CLICKABLE);
  if (!lv_obj_add_event_cb(view.layer, onLayerDeleted, LV_EVENT_DELETE, nullptr)) {
    lv_obj_delete(view.layer);
    view = {};
    return false;
  }

  // 2. 先建完整页面，任何失败都不启动网络
  view.on_items_updated = on_items_updated;
  view.seen_time_seq = TimeSyncService::instance().timeSyncSeq();
  view.seen_items_seq = TimeSyncService::instance().studyItemsSeq();
  view.back = createAction(view.layer, "返回", 90, 48, onBackClicked);
  auto *title = createLabel(view.layer, "扫码设置", &ui_zh_20, theme.text);
  if (!view.back || !title || !createInstructions() || !createStatusCard()) {
    lv_obj_delete(view.layer);
    return false;
  }
  lv_obj_set_pos(view.back, 24, 24);
  lv_obj_align(title, LV_ALIGN_CENTER, 0, -192);

  // 3. 轮询准备好后才提交启动请求
  view.timer = lv_timer_create(onStatusTimer, tPollMs, nullptr);
  if (!view.timer) {
    lv_obj_delete(view.layer);
    return false;
  }
  TL_LOGI("Portal setup page opened");
  TimeSyncService::instance().start();
  return true;
}

}
