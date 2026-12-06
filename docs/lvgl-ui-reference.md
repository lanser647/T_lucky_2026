# 从 PA-Sleep_K-Lite 的 LVGL 界面学什么

> 2026-12-06 迁入 T_lucky_2026。本笔记保留 2026-11-20 的源码阅读结论；小可链接仍指向 PA-Sleep_K-Lite，原礼物示例及出厂源码链接指向保留的旧目录。当前基线已改为提取 Desk Buddy，版本及迁移范围以 [迁移清单](baseline-migration-checklist.md) 为准。文中旧示例路线、计时核心和分区表均为参考，尚未迁入新工程。

**礼物项目最适合参考三个页面。** 时钟页演示如何只更新变化的文字，睡眠报告页演示网络结果晚于切页返回时怎么办，IMU 采集页演示按钮怎样操作一个独立运行的状态机。生日祝福、天气主页和番茄钟都可以从这三处找到对应的写法。

阅读基线为 2026-11-20 的 `feature/ota_test_rollback1119`，提交 `75047d79bfaa`。已检索 PA 仓库的业务代码和板级显示适配，沿正常启动、OTA、IMU 采集三个入口核对了实际调用。本机依赖记录为 ESP-IDF 5.5.5、LVGL 9.2.2、项目本地版本的 `esp_lvgl_port` 2.6.0。以下为静态分析，实板表现待验证。源码链接已按 T_lucky_2026 的目录位置核对。

## 源码怎么走

| 要查的事 | 从哪读 | 读到哪里就够用 |
| --- | --- | --- |
| 点屏、接管触摸 | [main.cpp](../../PA-Sleep_K-Lite/main/main.cpp)、[display.cpp](../../PA-Sleep_K-Lite/main/platform_services/display_service/display.cpp)、[K_Lite.c](../../PA-Sleep_K-Lite/common_components/K_Lite/K_Lite.c) | `app_main → display_init → bsp_display_start_with_config`。BSP 启动 LVGL 端口，注册显示设备和触摸输入设备 |
| 从启动进入页面 | [system.cpp](../../PA-Sleep_K-Lite/main/modules/system.cpp)、[k_speaker.cpp](../../PA-Sleep_K-Lite/k_core/k_speaker/k_speaker.cpp)、[k_face.cpp](../../PA-Sleep_K-Lite/k_core/k_speaker/k_face/k_face.cpp) | 正常模式由 `Speaker::begin → Face::begin → initStartupDisplayScreen` 选首屏。OTA 走 `beginOtaLite` 直接加载升级页。采集固件走独立的 `collection_ui_init` |
| 切页、返回、释放旧页 | [k_face.cpp](../../PA-Sleep_K-Lite/k_core/k_speaker/k_face/k_face.cpp)、[screen_lifecycle_manager.cpp](../../PA-Sleep_K-Lite/k_core/k_speaker/k_face/screen_lifecycle_manager.cpp)、[screen_display.cpp](../../PA-Sleep_K-Lite/k_core/k_speaker/k_face/screen_display/screen_display.cpp) | 第 365 行 `processDisplayScreenChange` 按页面枚举分派，`goBack` 明确各页的返回目标。新页加载后才通知生命周期管理器。各业务页实现分文件，但不少控件句柄仍集中在 `ScreenDisplay` |
| 状态图标为什么变化 | [system_state_manager.cpp](../../PA-Sleep_K-Lite/k_core/k_speaker/k_face/system_state_manager/system_state_manager.cpp)、[clock_screen.cpp](../../PA-Sleep_K-Lite/k_core/k_speaker/k_face/screen_display/clock_screen.cpp) | `SystemStateManager` 汇集连接和设备状态，同一状态值跳过重复处理。时钟页把状态映射成图标，同时可在进入页面时读出当前值 |
| 复用控件、设置和字形 | [设置菜单](../../PA-Sleep_K-Lite/k_settings_app/src/k_settings_app_main.cpp)、[共用控件](../../PA-Sleep_K-Lite/k_settings_app/src/k_settings_internal.cpp)、[亮度页](../../PA-Sleep_K-Lite/k_settings_app/src/k_settings_brightness.cpp)、[编译字库](../../PA-Sleep_K-Lite/assets/fonts) | 设置入口表把目标页和图标放在一起。相同按钮共用构造函数。亮度环拖动时即时预览，松手时才写 NVS。大号数字和中文文案分别生成字形子集 |

## 三个可以跟着源码读完的例子

### 时钟主页怎么刷新

`loadClockScreen()` 首次创建标签和一个 1 秒的 LVGL 定时器，每次进入页面都先读系统时间并显示。之后 `updateClockTime()` 先确认时钟页仍是活动页，再比较上次显示的小时、分钟，只有显示内容变化才改标签。`destroyClockScreen()` 先删定时器，再删根控件并清空指针。被缓存的时钟页仍可能收到定时回调，时分文字会跳过更新，电池条另有刷新逻辑。[clock_screen.cpp](../../PA-Sleep_K-Lite/k_core/k_speaker/k_face/screen_display/clock_screen.cpp)

礼物主页可以按这个方式显示时分。每次进页都向时钟服务取当前时间，RTC 尚未校准时显示“待校时”。天气有自己的更新时间。切回主页要能马上看到正确的时分，即使在设置页停了三分钟也一样。

### 天气请求回来时，用户已经去了别页

PA 的睡眠报告提供了一个从请求到控件的完整例子。第 422 行的页面分支先加载页面，再调用 `asyncQuerySleepReport()`。后台用一个正在查询的标志避免重复启动请求，结果经信号传给 `scheduleSleepReportMetrics()`。它复制结果数据，在 GUI 锁内调用 `lv_async_call`，回调执行后释放副本，投递失败时也会释放。收到结果时无需保留发起请求时那几个标签的指针。[页面入口](../../PA-Sleep_K-Lite/k_core/k_speaker/k_face/k_face.cpp) · [后台查询](../../PA-Sleep_K-Lite/k_core/iot_client/core_control/core_control.cpp) · [GUI 投递](../../PA-Sleep_K-Lite/k_core/k_speaker/k_face/screen_display/screen_display.cpp)

```mermaid
flowchart TD
    A["后台返回报告"] --> B["复制数据并投递到 LVGL"]
    B --> C["GUI 回调先缓存结果"]
    C --> D{"报告页仍可见？"}
    D -->|是| E["更新现有控件"]
    D -->|否| F["保留数据"]
    F -->|下次进页| E
```

这个先后顺序可以在 `showSleepReportMetrics()` 和 `loadSleepReportScreen()` 中对照。前者先存数据，再检查页面是否存在、是否活动，后者进页时恢复缓存。PA 这份缓存保存在内存里。礼物天气服务可以持有城市、最近一次成功的天气和数据时间。如果希望断电后仍能显示旧天气，再把最近成功结果持久化。验收时故意在请求返回前切去设置，回来应能看见新数据，断网时应能区分旧数据和首次尚无数据。[sleep_report_screen.cpp](../../PA-Sleep_K-Lite/k_core/k_speaker/k_face/screen_display/sleep_report_screen.cpp)

### 番茄钟的按钮和倒计时怎么分工

你熟悉的 IMU 采集模式是最短的阅读入口。先读 `primaryCallback()`，按钮根据当前状态调用开始采集、申请正样本或确认样本的接口。再读 `timerCallback()`，它每 100 ms 取一份 `Stats`，只有影响布局的字段变化才调用 `refreshLayout()`。倒计时和样本录制阶段可以每 100 ms 更新数值，其他阶段约每秒刷新。控件创建、布局更新、数字更新各有位置。一个细节是 `startSession()` 仍会在调用链里同步打开 SD 会话，天气 HTTP 请求这类慢操作应由后台执行。[采集页面](../../PA-Sleep_K-Lite/main/platform_services/imu_service/imu_collection_ui.cpp) · [采集服务](../../PA-Sleep_K-Lite/main/platform_services/imu_service/imu_collection.cpp)

在礼物项目里，“开始”“暂停”后续若单独提取旧计时核心，可以调用其 `pomo_start()`、`pomo_pause()`，页面读 `pomo_get_state()` 显示剩余时间。页面的 LVGL 定时器只负责刷新文字。真正到期由计时服务的 `expire_cb()` 处理，它会更新阶段和 `finished_seq`。当前出厂页面在打开时会把已见序号设为最新值，只靠它会错过离页期间的提醒。可以由常驻的提醒逻辑消费这个序号，页面开关不影响计时，也能避免重新进页重复弹出。[礼物计时核心](../../gift_for_jingjing_ESP32-S3-Touch-AMOLED-2.16/firmware/brookesia/components/Pomodoro/pomodoro_timer.c) · [礼物现有页面](../../gift_for_jingjing_ESP32-S3-Touch-AMOLED-2.16/firmware/brookesia/components/Pomodoro/Pomodoro.cpp)

## 生日页、静置和响铃

| 礼物功能 | PA 提供的具体做法 | 在礼物上怎么验 |
| --- | --- | --- |
| 开机祝福和跳过 | 参考 `initStartupDisplayScreen()` 先判断条件再选首屏，以及设置页区分操作和保存。礼物用一个 NVS 开关决定是否进祝福页。“跳过”只导航到主页。固定文案单独整理，检查朋友名字的字形 | 点跳过，重启仍有祝福。设置中关闭，重启直达主页。断网也能完整显示 |
| 静置回时钟 | `ScreenIdleMonitor` 用单调时间记录触摸，把“切到时钟”和“屏幕熄灭”做成两个动作。PA 的待机阈值是两分钟。礼物首版可在 LVGL 中读取 `lv_display_get_inactive_time()`，阈值按礼物体验决定。祝福页和正在响铃时是否允许自动切页，应有明确规则 | 连续触摸不会误回主页。离开设置后等待约定时间，自动回到时钟。若选择调暗，检查恢复亮度的第一次触摸是否误触按钮。[空闲监视](../../PA-Sleep_K-Lite/k_core/idle_monitor/screen_idle_monitor.cpp) |
| 番茄结束、闹钟响铃 | PA 提示层优先挂在 `lv_layer_top()`，多个业务可以复用。原实现切页时主动隐藏，普通提示约三秒后关闭。礼物可复用顶层显示方式，闹钟的“正在响铃”交给闹钟服务持有，按“停止”后同时停声、关闭提示 | 设 5 秒番茄钟并退回主页，到时只提示一次。另设一分钟后的闹钟，停留在设置页，仍能看见“停止”，按下后声音结束。[公共提示层](../../PA-Sleep_K-Lite/k_core/k_speaker/k_face/screen_display/screen_display.cpp) |

## 哪些地方要按礼物项目调整

- **两块板的显示参数不同。** PA 的 BSP 向 LVGL 注册 **472 × 466**，面板水平偏移 3，时钟图标和表情资源多按 **466 × 466** 布局。正常显示入口显式选用 PSRAM 整屏单缓冲和全刷，`dummy_draw` 用来在 LVGL 和直写面板的表情引擎之间交接。礼物屏是 **480 × 480**。若从微雪 02 示例起步，可以沿用其 BSP 点屏、触摸和 GUI 锁，自己写页面。礼物 6.1 出厂工程另有 12 行双缓冲，明确将 GUI 任务栈放在内部 RAM。布局应按实际可见区域对齐，上板时尤其要看好友名字是否完整、“跳过”和“停止”是否容易点中。[PA 板定义](../../PA-Sleep_K-Lite/common_components/K_Lite/include/bsp/display.h) · [PA 显示配置](../../PA-Sleep_K-Lite/main/platform_services/display_service/display.cpp) · [礼物 02 入口](../../gift_for_jingjing_ESP32-S3-Touch-AMOLED-2.16/examples/esp-idf/02_lvgl_demo_v9/main/main.c) · [礼物出厂显示配置](../../gift_for_jingjing_ESP32-S3-Touch-AMOLED-2.16/firmware/brookesia/main/main.cpp)
- **页面销毁和业务结束要分别定义。** PA 的普通 LVGL 页最多缓存两项，按首次进入顺序淘汰，再次命中不调整顺序。实际实现只排除表情直绘页，音乐页参与缓存。离开音乐页时导航器会显式调用 `exitMusic()` 停播放。礼物番茄钟和闹钟恰好需要离页继续运行，适合借鉴“先加载新页、再清理旧页定时器和控件”的顺序。是否需要两页缓存等实测内存后再定。[页面生命周期](../../PA-Sleep_K-Lite/k_core/k_speaker/k_face/screen_lifecycle_manager.cpp) · [音乐页](../../PA-Sleep_K-Lite/k_music_app/src/k_music_app_main.cpp)
- **后台更新要沿调用链检查锁。** PA 的 LVGL 端口持递归锁执行 `lv_timer_handler()`。报告页向 GUI 投递时也使用这把锁。OTA 下载回调则直接写普通 `int _ota_current_progress`，GUI 定时器读取它，这条路径未见同一把锁或原子同步。它的“按需更新百分比”可以借鉴。天气这类多字段数据宜按值交接，单个进度值可用原子或队列。操作控件集中在 GUI 上下文，避免将已经销毁的标签指针留给后台任务。[LVGL 端口](../../PA-Sleep_K-Lite/common_components/espressif__esp_lvgl_port/src/lvgl9/esp_lvgl_port.c) · [下载回调](../../PA-Sleep_K-Lite/k_core/iot_client/ota/ota_operations.cpp) · [进度字段](../../PA-Sleep_K-Lite/k_core/k_speaker/k_face/screen_display/screen_display.hpp) · [OTA 页面](../../PA-Sleep_K-Lite/k_core/k_speaker/k_face/screen_display/ota_screen.cpp)

第一次上板可借鉴 PA 工厂测试的顺序。它在三圈和中心共放 25 个触摸目标，随后轮显红、绿、蓝。礼物的第一次验证可以缩到中心、四边附近和“跳过”按钮，直接确认坐标、圆角和可点击区域，再接天气和计时。[screen_test.cpp](../../PA-Sleep_K-Lite/factory_test/screen/screen_test.cpp)
