# T_lucky_2026 · 项目记忆与工作约定

更新于 2026-12-06。当前约定以本节和 [迁移清单](docs/baseline-migration-checklist.md) 为准；后面的微雪出厂工程资料保留为历史参考。

## 当前项目与范围

1. 新工程：`/home/lsq/workplace/T_lucky_2026`。
2. 源工程：`/home/lsq/workplace/desk-buddy-main`。后续以这里的实际源码、组件及配置为迁移依据。
3. 本地 Git 已初始化，当前分支 `main`，origin 为 <https://github.com/lanser647/T_lucky_2026.git>。本轮开始时尚无提交；文档承接不自动 commit 或 push。
4. 基线沿用 Desk Buddy 的驱动、微雪 BSP、LVGL、LVGL 适配器及完整显示适配路径。保留其自定义面板初始化、旋转、缓冲、DMA 中转、刷新完成通知、触摸映射、亮度和屏幕电源接口。
5. RTC、电源、按键、音频、IMU 提取硬件能力和必要依赖；礼物页面与功能自己编写，参考小可 PA-Sleep_K-Lite 的代码风格。Desk Buddy 的 Brookesia 桌面、应用、素材及业务行为不列入本轮迁移范围。
6. 当前只准备迁移和静态检查。已完成资料承接、清单核对及平台源码提取；第三方组件以固定快照放入 components，平台接口在 main/platform。已做静态结构检查，app_main 仅打印准备状态。构建、最小页面、烧录及上板验证留到后续，不能把静态检查记为运行通过。

项目目标仍是送给朋友的桌面礼物：生日祝福和提醒、时钟、天气，后续按需要扩展番茄钟或闹钟。页面、导航、设置和业务服务由本项目掌握。

本工程源码入口与调用约定见 [平台基线](docs/platform-baseline.md)，来源及组件版本见 [来源记录](docs/source-provenance.json)。

## 当前阅读入口

| 目的 | 阅读入口 | 用途 |
| --- | --- | --- |
| 开始迁移 | [迁移清单](docs/baseline-migration-checklist.md) | 版本、保留与拆取范围、显示调用链、静态检查结果及后续待办 |
| 显示和触摸 | [显示实现](../desk-buddy-main/main/services/display_service.cpp)、[显示接口](../desk-buddy-main/main/services/display_service.hpp) | 完整继承显示适配，不改回 BSP 默认点屏路径 |
| 组件版本 | [源主清单](../desk-buddy-main/main/idf_component.yml)、[锁文件](../desk-buddy-main/dependencies.lock)、[源配置](../desk-buddy-main/sdkconfig.defaults) | 区分声明范围、实际解析版本和硬件配置 |
| 板级硬件 | [微雪 BSP](../desk-buddy-main/managed_components/waveshare__esp32_s3_touch_amoled_2_16)、[源服务目录](../desk-buddy-main/main/services) | 共用 I²C、触摸、音频及 RTC/PMU/按键/IMU 的提取入口 |
| 学状态机和任务编排 | [OTA 参考笔记](docs/ota-state-machine-reference.md) | 小可调用链、阶段分派、持久化与失败处理；是历史阅读笔记 |
| 自写 LVGL 页面 | [LVGL 参考笔记](docs/lvgl-ui-reference.md) | 页面生命周期、后台数据与 GUI 交接、计时和提醒；按新工程适配器重新核对接口 |

源工程本地无 `.git`，不能推断其提交号或工作区是否干净。当前锁文件记录 IDF 6.1.0 / LVGL 9.4.0 / BSP 2.0.1 / esp_lvgl_adapter 0.6.4；关键文件 SHA-256 见迁移清单。旧文中的 IDF 5.5.5 02 示例、IDF 6.1 出厂兼容 BSP、12 行缓冲均不作为本工程当前基线。

## 礼物代码的写法

本项目自己写的 C/C++ 以容易顺着调用链阅读为目标。参考小可时，先用本工程的 OTA 或 LVGL 笔记定位一个相似实现，需要确认细节再读对应函数。用本项目的接口、数据和命名表达同一思路。

- **排版和命名。** 修改已有文件时沿用所在模块的缩进、括号、命名和日志风格，格式调整限于本次改动。新建独立 C++ 模块时，可参照小可 OTA 使用两空格缩进、类型名大驼峰、方法名小驼峰。C 模块沿用相邻 C 接口的写法。名字写出动作和对象，时间变量或参数带单位，如 `remaining_ms`。
- **入口能读出业务顺序。** 参照小可 OTA 的 `run()`、`runStage()` 和各阶段处理函数。番茄钟这种有暂停、恢复、到期的功能，可以用枚举表达状态，让读者在一处看清事件导致的状态变化。生日页的“跳过”只需导航，一次回调能说清就直接写。
- **页面和任务各自负责什么要看得见。** 按钮回调表达用户做了什么，计时服务持有倒计时，页面读取当前值来显示。遇到跨任务传递，能从接口或就近的短注释看出谁发、谁收、传值还是传指针、指针何时失效。涉及控件的异步回调要能处理用户已经切页的情况。
- **注释解释决定，日志帮助验证。** 优先解释时序、单位、资源归属和失败后的处理。例如说明为何亮度在拖动时预览、在松手时保存。状态转换和实际失败处可记录事件、状态或错误码，高频刷新按需记录。
- **方便对照学习。** 实现功能后，交代最值得先读的入口、一条真实调用链，以及一个可在日志或板上验证的操作。比如“开始 5 秒番茄钟后切回主页，到期只提醒一次”。注明已做的验证和仍待上板的现象。

## 历史资料：微雪官方示例与出厂工程

以下承接旧窗口的原始调研。调研时间、版本和运行结论属于旧仓库；所有原示例、出厂源码及资源链接仍指向保留的旧目录。其“推荐顺序”“当前工程”“尚未创建新工程”等描述只记录当时状态，不覆盖上面的当前项目约定。旧路线已由 Desk Buddy 提取路线替代。

更新于 2026-11-20。代码基线为 `factory-20261030` 分支的 `ba8086afca13`。本次核对了工作区、微雪官方资料、两版出厂镜像及指定版本的板定义。记录的运行行为来自源码。本轮未构建固件、烧录或做实板测试。

### 项目目标与下次阅读入口

做一台可以送给朋友的桌面时钟。开机默认显示独立的生日祝福页，可跳过本次，在设置中可关闭开机祝福。平时显示时钟和天气，另有番茄钟、闹钟。小智是可选功能。学习目标是自己写 LVGL 页面、梳理 ESP32-S3 的外设和任务，再逐项用实板验证。

建议从 ESP-IDF 5.5.5 的 `02_lvgl_demo_v9` 派生独立礼物工程，继续使用微雪的板级支持包（BSP），自己掌握页面、设置、时钟和提醒的逻辑。完整出厂工程保留作对照。如果第一版就需要原样使用小智，ESP-IDF 6.1 出厂工程内新增礼物主页的移植量更小。两条路线均为建议，尚未创建新工程。

| 下次要做的事 | 先读这里 | 可以直接定位到的内容 |
| --- | --- | --- |
| 点屏、写第一个按钮 | [02 的入口](../gift_for_jingjing_ESP32-S3-Touch-AMOLED-2.16/examples/esp-idf/02_lvgl_demo_v9/main/main.c)、[组件清单](../gift_for_jingjing_ESP32-S3-Touch-AMOLED-2.16/examples/esp-idf/02_lvgl_demo_v9/main/idf_component.yml) | `bsp_display_start()` → 加 GUI 锁 → `lv_demo_benchmark()` → 解锁。这里是替换成自写页面的入口 |
| 修改出厂开机流程或桌面 | [出厂 main.cpp](../gift_for_jingjing_ESP32-S3-Touch-AMOLED-2.16/firmware/brookesia/main/main.cpp) | `start_brookesia_display()` 建立显示与触摸，`app_main()` 建立开机加载层、读设置、装应用、开放触摸 |
| 查板级驱动、显示方向或引脚 | [出厂 BSP](../gift_for_jingjing_ESP32-S3-Touch-AMOLED-2.16/firmware/brookesia/components/esp32_s3_touch_amoled_2_16)、[板级兼容实现](../gift_for_jingjing_ESP32-S3-Touch-AMOLED-2.16/firmware/brookesia/components/esp32_s3_touch_amoled_2_16/src/bsp_compat.c)、[原理图](../gift_for_jingjing_ESP32-S3-Touch-AMOLED-2.16/schematic/ESP32-S3-Touch-AMOLED-2.16-Schematic.pdf) | 总线、面板、触摸句柄的来源，亮度、边缘坐标和存储适配 |
| 做时钟、校时或闹钟 | [RTC 服务](../gift_for_jingjing_ESP32-S3-Touch-AMOLED-2.16/firmware/brookesia/components/rtc_service/rtc_service.c)、[Settings.cpp](../gift_for_jingjing_ESP32-S3-Touch-AMOLED-2.16/firmware/brookesia/components/Settings/Settings.cpp) | 前者从 RTC 给系统授时，后者在 Wi-Fi 获得 IP 后启动 SNTP 网络校时 |
| 做番茄钟 | [计时状态与接口](../gift_for_jingjing_ESP32-S3-Touch-AMOLED-2.16/firmware/brookesia/components/Pomodoro/pomodoro_timer.h)、[计时实现](../gift_for_jingjing_ESP32-S3-Touch-AMOLED-2.16/firmware/brookesia/components/Pomodoro/pomodoro_timer.c)、[现有页面](../gift_for_jingjing_ESP32-S3-Touch-AMOLED-2.16/firmware/brookesia/components/Pomodoro/Pomodoro.cpp) | 先看 `pomo_start`、`expire_cb`、`pomo_get_state`。页面通过这些接口显示状态 |
| 做设置、天气联网或响铃 | [Wi-Fi 与电池状态](../gift_for_jingjing_ESP32-S3-Touch-AMOLED-2.16/firmware/brookesia/components/system_status)、[WLAN 配网页](../gift_for_jingjing_ESP32-S3-Touch-AMOLED-2.16/firmware/brookesia/components/Settings/ui/WlanPage.cpp)、[共享音频接口](../gift_for_jingjing_ESP32-S3-Touch-AMOLED-2.16/firmware/brookesia/components/bsp_extra/include/bsp_board_extra.h) | 连接、重连、状态快照、音频会话独占与音量 |
| 判断能否保留小智 | [小智组件](../gift_for_jingjing_ESP32-S3-Touch-AMOLED-2.16/firmware/brookesia/components/XiaozhiApp)、[依赖清单](../gift_for_jingjing_ESP32-S3-Touch-AMOLED-2.16/firmware/brookesia/components/XiaozhiApp/idf_component.yml)、[第三方来源](../gift_for_jingjing_ESP32-S3-Touch-AMOLED-2.16/firmware/brookesia/components/XiaozhiApp/third_party/xiaozhi_esp32/README.md) | 本地应用、激活、传输、音频、界面和上游代码边界 |
| 设计新功能的状态机 | [PA-Sleep_K-Lite 的 OTA 状态机阅读笔记](docs/ota-state-machine-reference.md) | 对照阶段分派、重启恢复和失败收尾。生日页区分本次跳过与长期设置，番茄钟和闹钟分别管理计时和显示 |
| 写 LVGL 主页、接后台数据和跨页提醒 | [PA-Sleep_K-Lite 的 LVGL 界面阅读笔记](docs/lvgl-ui-reference.md) | 时钟页按分钟更新文字，报告页处理切页后返回的数据，IMU 采集页用状态快照驱动按钮和数值显示 |

以后从这张表进入有关文件。切换分支、升级依赖或更换 SDK 时，先用 `git status --short` 看工作区，再用 `git diff --name-status ba8086afca13 HEAD` 看已提交的变化。有本地改动再看对应文件的 diff。更新受影响的结论和上板结果即可。

### 仓库与工具链

基线有 2,491 个 Git 跟踪文件。全树清点并检索了文本，细读了第一方入口、组件清单、板级适配、相关业务实现与现有构建日志。第三方库、生成的图片数组按来源归档，镜像按分区表和应用描述核对。仓库根目录没有 ESP-IDF 工程入口。

| 位置 | 内容、版本和用途 |
| --- | --- |
| [ESP-IDF 示例](../gift_for_jingjing_ESP32-S3-Touch-AMOLED-2.16/examples/esp-idf) | 5 个独立工程。`01_AXP2101` 用本地 XPowersLib 验证 PMU。`02_lvgl_demo_v9` 是显示和触摸起点。`03_esp-brookesia` 演示桌面、导航和 SquareLine。`04_Immersive_block` 演示 IMU 驱动图形。`05_Spec_Analyzer` 演示麦克风采样和 FFT。示例 CI 矩阵为 **5.5.5 / 6.0.2** |
| [Arduino 示例](../gift_for_jingjing_ESP32-S3-Touch-AMOLED-2.16/examples/arduino) | 7 个草图依次为显示文字、ASCII 表、电源数据、IMU 曲线、LVGL Widgets、ES7210 采音、ES8311 放音。Arduino-ESP32 3.3.11，随附 LVGL **8.4.0**、GFX 1.6.4、SensorLib 0.3.3、XPowersLib 0.2.6。可对照 [pin_config.h](../gift_for_jingjing_ESP32-S3-Touch-AMOLED-2.16/examples/arduino/libraries/Mylibrary/pin_config.h)。自写 IDF 界面使用 LVGL **9** 的 API |
| [10 月出厂工程](../gift_for_jingjing_ESP32-S3-Touch-AMOLED-2.16/firmware/brookesia) | IDF 版本约束为 **≥6.1、<6.2**。有 24 个本地组件目录，经 [工程 CMake](../gift_for_jingjing_ESP32-S3-Touch-AMOLED-2.16/firmware/brookesia/CMakeLists.txt) 从 03 示例引入 Brookesia 核心和 SquareLine 应用。核心清单约束 LVGL `9.4.*`。单独复制 `firmware/brookesia/` 会丢掉这两个相对路径依赖 |
| [固件镜像](../gift_for_jingjing_ESP32-S3-Touch-AMOLED-2.16/firmware)、[分区表](../gift_for_jingjing_ESP32-S3-Touch-AMOLED-2.16/firmware/brookesia/partitions.csv) | `FactoryOnly_20261030.bin` 为 16 MiB 合并镜像，应用描述写明 IDF v6.1。实际分区含 `model` 960 KiB、`factory` 8 MiB、`storage` 6 MiB，以及 NVS、`otadata`、PHY。未划分 `ota_0/ota_1`。旧 `FactoryOnly-260318.bin` 的 `factory` 是桌面，`ota_0` 是独立的 `xiaozhi` 2.2.4，二者均为 IDF v5.5.2。旧版小智的进出方式不能直接推断新版行为 |
| [资源](../gift_for_jingjing_ESP32-S3-Touch-AMOLED-2.16/firmware/brookesia/spiffs)、[资源构建](../gift_for_jingjing_ESP32-S3-Touch-AMOLED-2.16/firmware/brookesia/main/CMakeLists.txt) | `/spiffs` 放内置音频和字体。20 px、30 px 中文字体在构建时从 `xiaozhi-fonts` 加入。可选 microSD 经 [storage_service](../gift_for_jingjing_ESP32-S3-Touch-AMOLED-2.16/firmware/brookesia/components/storage_service) 按需挂载到 `/sdcard`。媒体用完文件后释放挂载占用 |
| [原理图](../gift_for_jingjing_ESP32-S3-Touch-AMOLED-2.16/schematic)、[机械尺寸](../gift_for_jingjing_ESP32-S3-Touch-AMOLED-2.16/dimensions)、[官方说明](../gift_for_jingjing_ESP32-S3-Touch-AMOLED-2.16/docs) | 电气连接优先查原理图第 1 页。尺寸资料单独存放在 RAR 压缩包中 |
| [构建工作流](../gift_for_jingjing_ESP32-S3-Touch-AMOLED-2.16/.github/workflows/examples.yml)、[脚本](../gift_for_jingjing_ESP32-S3-Touch-AMOLED-2.16/scripts)、[测试](../gift_for_jingjing_ESP32-S3-Touch-AMOLED-2.16/tests)、[配置](../gift_for_jingjing_ESP32-S3-Touch-AMOLED-2.16/config)、[发布工具](../gift_for_jingjing_ESP32-S3-Touch-AMOLED-2.16/releases) | 主机测试覆盖示例发现、构建路由、仓库规范与打包。常规示例 CI 不构建 6.1 出厂整机。[出厂诊断工具](../gift_for_jingjing_ESP32-S3-Touch-AMOLED-2.16/firmware/brookesia/tools) 可在对应固件运行后经串口读 UI、抓屏，供后续实测 |

**本机线索。** `~/esp/esp-idf` 的 Git 标签为 `v5.5.5`，`~/esp/esp-idf-v6.1` 为 `v6.1`。当前 `.vscode/settings.json` 把 CMake 指向 `firmware/brookesia`，既有 `firmware/brookesia/build/log/` 记录了用 5.5 环境配置 6.1 工程时发生的依赖求解失败。6.1 源码已在本机，本次未验证其工具链和依赖是否齐备。切到 02 学习时，应将工程目录和 SDK 一起核对。

**两套 BSP。** 02 声明注册表组件 `waveshare/esp32_s3_touch_amoled_2_16 ^2.0.1` 和 LVGL `9.*`。10 月出厂工程则用仓库里的同名兼容层，再由 Board Manager 0.7.4 从固定提交 `eaa50c44` 的微雪板定义生成描述表，搭配 `esp_lvgl_adapter 0.7.3`、`esp_codec_dev 2.0.0-beta5`。出厂组件目录的旧 README 仍引用注册表 BSP 2.0.1 和 Codec 1.5.11。选依赖应看目标工程的清单。本仓库忽略 `managed_components/` 和 `dependencies.lock`，版本范围与实际解析版本要分开记录。[出厂主清单](../gift_for_jingjing_ESP32-S3-Touch-AMOLED-2.16/firmware/brookesia/main/idf_component.yml) · [出厂板级清单](../gift_for_jingjing_ESP32-S3-Touch-AMOLED-2.16/firmware/brookesia/components/esp32_s3_touch_amoled_2_16/idf_component.yml) · [示例 BSP 2.0.1 依赖](https://components.espressif.com/components/waveshare/esp32_s3_touch_amoled_2_16/versions/2.0.1/dependencies?language=en)

### 实板硬件与驱动

ESP32-S3R8 双核最高 240 MHz，8 MB PSRAM、16 MB Flash，支持 2.4 GHz Wi-Fi 和 BLE 5。2.16 英寸 AMOLED 的逻辑画布为 480 × 480，面板可见区域四角有圆角。Type-C 用于供电、烧录和日志，有板载天线、可切换的 IPEX 天线座和 MX1.25 2P 的 3.7 V 锂电池接口。[微雪硬件与引脚](https://docs.waveshare.net/ESP32-S3-Touch-AMOLED-2.16/) · [板卡外观](../gift_for_jingjing_ESP32-S3-Touch-AMOLED-2.16/docs/assets/ESP32-S3-Touch-AMOLED-2.16-details-1.jpg)

下表的 I²C 地址统一为 **7 位**。微雪板定义中的 Codec 和触摸配置使用了移位写法，如 ES8311 的 `0x30` 对应总线探测地址 `0x18`。

| 外设 | 信号与引脚 | 出厂驱动和复用要点 |
| --- | --- | --- |
| CO5300 AMOLED | QSPI 数据 D0–D3 对应 GPIO4–7，CLK 38、CS 12、RST 39 | SPI2、RGB565，`esp_lcd_co5300 2.0.2`。亮度写面板命令。出厂使用 12 行 PSRAM 双绘图缓冲、4092 字节传输上限和内部 DMA 中转，并在刷新前将区域边界按像素对齐 |
| 共享 I²C 与触摸 | I²C0 的 SDA 15、SCL 14。触摸 `0x5A`，INT 11、RST 40 | 微雪产品标注 **CST9220**，10 月固件依赖 **esp_lcd_touch_cst9217 2.0.0**。板定义交换 X/Y 并镜像 Y，本地适配将有效坐标限制在 0–479。实板验证四边、四角附近和滑动方向 |
| AXP2101 电源管理 | `0x34`，共享 I²C，PWR 接 PMU | 板定义负责外设供电，`system_status` 读取电池与充电状态。多个器件通过 BSP 共用一个 I²C 主机句柄 |
| PCF85063ATL RTC | `0x51`，共享 I²C，INT 接 GPIO13 | `rtc_service` 使用 `waveshare/pcf85063a 2.0.0`。可读日历，芯片支持闹钟中断。RTC 维持走时和 S3 被唤醒是两项独立的实板测试 |
| QMI8658 六轴 IMU | 板上地址 `0x6B`，INT1 17、INT2 21 | 3 轴加速度和 3 轴陀螺，出厂 `Motion`、IDF 04 可对照。若“静置”指一段时间无人触摸，首页只需利用 UI 空闲时间 |
| ES8311 播放、ES7210 采集 | `0x18 / 0x40`，共用 MCLK 42、BCLK 9、WS 45。S3 发出播放数据用 GPIO8，接收麦克风数据用 GPIO10，功放使能 46 | 播放走 I²S STD。出厂把输入改为 4 槽 TDM，映射两个实物麦克风、一个播放回声参考和一个空槽。闹铃可走本地扬声器，小智使用同一套音频设备 |
| microSD | CMD 1、CLK 2、D0 3，原理图还标 SDCS 41 | 微雪概览把接口列为 SD SPI。10 月固件固定版本的板定义实际选择 **1-bit SDMMC**。空卡槽在此固件中允许正常启动 |
| 下载、串口、按键 | 原生 USB D− 19、D+ 20，UART0 TX 43、RX 44，BOOT 0、用户键 18 | 出厂默认 USB Serial/JTAG，GPIO18 为上拉、按下接地。USB 无法枚举时，官方流程是按住 BOOT 接入 USB，松开后进入下载模式 |

定位硬件差异时，可核对 [在线原理图](https://www.waveshare.net/w/upload/1/14/ESP32-S3-Touch-AMOLED-2.16-Schematic.pdf)、[固定版本外设定义](https://github.com/waveshareteam/waveshare_boards/blob/eaa50c44a785de63f4e4b07ea392fd6952f0f8c9/boards/esp32_s3_touch_amoled_2_16/board_peripherals.yaml)、[设备定义](https://github.com/waveshareteam/waveshare_boards/blob/eaa50c44a785de63f4e4b07ea392fd6952f0f8c9/boards/esp32_s3_touch_amoled_2_16/board_devices.yaml)、[面板初始化表](https://github.com/waveshareteam/waveshare_boards/blob/eaa50c44a785de63f4e4b07ea392fd6952f0f8c9/boards/esp32_s3_touch_amoled_2_16/setup_device.c) 和 [本地板级修订入口](../gift_for_jingjing_ESP32-S3-Touch-AMOLED-2.16/firmware/brookesia/components/esp32_s3_touch_amoled_2_16/board_amend.yaml)。

### 出厂程序已经实现的链路

**启动和显示。** `app_main` 先启显示与触摸适配器、注册 GUI 锁、暂时屏蔽输入，画出加载层后点亮面板。然后依次初始化 NVS、RTC、SD 服务、聊天记录、SPIFFS 和音频，建立 Brookesia 的 `Phone` 桌面并安装应用。最后启动状态栏时钟、电池/Wi-Fi 监视，结束加载并恢复触摸。若沿用桌面，生日页应在 NVS 已读且输入已恢复时接管首屏，否则“跳过”会失效。GUI 回调会碰 Flash，出厂在代码中显式把 LVGL 任务栈放进内部 RAM，绘图缓冲仍在 PSRAM。[出厂入口](../gift_for_jingjing_ESP32-S3-Touch-AMOLED-2.16/firmware/brookesia/main/main.cpp)

**界面与服务。** Brookesia 管理应用的安装、启动、暂停、关闭和导航。出厂有设置、计算器、画板、频谱、音乐、图库、视频、录音、番茄钟、阅读器、Motion、小智等。注册表另负责加载已注册应用。独立 Gravitysphere 在安装循环中跳过，重力球由 Motion 提供。字体、存储、音频会话等有单独组件。Wi-Fi 重连和电池监视目前仍与桌面状态栏耦合。重写界面时，网络或定时任务更新状态，通过消息或受保护的 GUI 路径刷新屏幕。[本地组件](../gift_for_jingjing_ESP32-S3-Touch-AMOLED-2.16/firmware/brookesia/components) · [系统状态接口](../gift_for_jingjing_ESP32-S3-Touch-AMOLED-2.16/firmware/brookesia/components/system_status/include/system_status.hpp)

**三种时间来源各有职责。**

- 断网开机用外部 RTC。`rtc_service_init` 取得共享 I²C 句柄，检查振荡器停止位、日期合法性，再给系统授时。当前实现以 2000 年为基准换算两位年份，接受 2020–2069。若 RTC 无效，出厂只记日志，礼物首页应显示“待校时”。
- 联网后由 SNTP 校正系统钟。现有 Settings 在 STA 获得 IP 后启动，成功回调才设置 `CST-8`，这条路径未写回外部 RTC。建议开机即应用目标时区，约定 RTC 存 UTC、本地时间只在显示与闹钟规则处换算。外部驱动写年份用 1970 基准，若直接传 2026，它会写入 56，按本地现行读法会得到 2056。增加回写时要成对验证年份和时区。[本地 RTC 实现](../gift_for_jingjing_ESP32-S3-Touch-AMOLED-2.16/firmware/brookesia/components/rtc_service/rtc_service.c) · [该版驱动源码](https://github.com/waveshareteam/Waveshare-ESP32-components/blob/9daffb7168b3c093a330da700988a22092294eef/sensor/pcf85063a/pcf85063a.c) · [乐鑫系统时间](https://docs.espressif.com/projects/esp-idf/en/v5.5.5/esp32s3/api-reference/system/system_time.html)
- 番茄钟用单调计时 `esp_timer` 计算剩余时长，网络校时不会改变一段专注的长度。当前默认专注 25 分钟、短休 5 分钟、长休 15 分钟，每 4 段专注后进入长休。到期选好下一阶段并等待启动。关闭页面后底层计时继续。NVS 保存三种时长，运行进度只在 RAM。现有到期提示是页内文字，在别的页面要收到提醒，需加全局通知。[计时引擎](../gift_for_jingjing_ESP32-S3-Touch-AMOLED-2.16/firmware/brookesia/components/Pomodoro/pomodoro_timer.c) · [番茄钟页面](../gift_for_jingjing_ESP32-S3-Touch-AMOLED-2.16/firmware/brookesia/components/Pomodoro/Pomodoro.cpp)

### 礼物功能与上板验收

| 功能 | 可复用的部分与需要补的工作 | 一次能看见结果的测试 |
| --- | --- | --- |
| 开机生日祝福、跳过和设置 | 自写一个 LVGL 页面，默认开启。跳过仅影响本次开机，设置开关写入 NVS。固定文案可做中文字形子集，尤其确认朋友名字的每个字。出厂 [app_fonts](../gift_for_jingjing_ESP32-S3-Touch-AMOLED-2.16/firmware/brookesia/components/app_fonts) 提供另一种从 SPIFFS 加载中文字库的实现 | 初次启动出现祝福。点跳过可进主页，重启仍出现祝福。在设置里关闭后重启直达主页，再开启可恢复。全程可断网 |
| 静置时钟与天气 | 出厂状态栏有真实时钟。SquareLine [天气示意页](../gift_for_jingjing_ESP32-S3-Touch-AMOLED-2.16/examples/esp-idf/03_esp-brookesia/components/brookesia_app_squareline_demo/ui/screens/ui_screen_weather.c) 固定显示纽约、26°C。自写默认主页，后台按所选城市获取天气，保存最近结果和更新时间。待定项是朋友所在城市、天气源、刷新周期。静置暂按无触摸理解，可降低亮度，时钟只在显示值变化时重绘 | 无 Wi-Fi 也能进主页、看时间。联网后核对城市和更新时间，再断网检查能否看到上次的天气和数据时间。持续显示时实测亮度和耗电 |
| 番茄钟 | 迁移 `pomodoro_timer.c/.h` 的状态和接口，自写界面与全局提醒。整个出厂 Pomodoro 组件依赖 Brookesia 且声明 6.1，移到 5.5.5 时单独验证计时核心 | 设置 5 秒，启动后退回主页，到时只提醒一次。再验证暂停、恢复、重设以及重启后时长设置仍在 |
| 闹钟 | SquareLine [闹钟示意页](../gift_for_jingjing_ESP32-S3-Touch-AMOLED-2.16/examples/esp-idf/03_esp-brookesia/components/brookesia_app_squareline_demo/ui/screens/ui_screen_alarm.c) 有时间和开关。尚缺保存、后台调度、响铃和停止。首版可在有电运行时按本地钟调度，用音频会话播放内置铃声。后续如需深睡，再接 RTC 中断和唤醒。驱动提供 `pcf85063a_set_alarm`，此版只匹配时、分、秒。库中的 [Arduino 闹钟示例](../gift_for_jingjing_ESP32-S3-Touch-AMOLED-2.16/examples/arduino/libraries/SensorLib/examples/PCF85063_AlarmByUnits/PCF85063_AlarmByUnits.ino) 默认引脚与本板不同 | 设一分钟后的闹钟，切到别页、断网，准点响一次，点停止。重启核对配置，校时跨越触发点时检查重复响铃。RTC 保时、深睡唤醒、PMU 关机后的行为分别实测 |
| 小智 AI | 当前分支含可读可改的 [XiaozhiApp](../gift_for_jingjing_ESP32-S3-Touch-AMOLED-2.16/firmware/brookesia/components/XiaozhiApp)。本地主要源文件标 Apache-2.0，上游 `78/xiaozhi-esp32` 及随附 OGG 解封装代码使用 MIT。当前路径含服务激活、WebSocket、ESP-SR 唤醒、双麦与回声参考、Opus 和扬声器，完整对话需要网络与后端。模型、字体、音频资源和云服务有各自的使用条件 | 后续如选用，先在 6.1 基线上验证配网、激活、一次完整问答。再验证退出后闹钟能取得扬声器，断网时礼物首页仍可用 |

**推荐的动手顺序。** 第一次先观察板上原有固件，记下显示、触摸、扬声器和是否带电池。接着用 02 做一个可点击按钮，走通“构建 → 烧录 → 日志 → 触摸反馈”。第二次做生日页、跳过和 NVS 开关。这是最早能交给朋友体验的功能。然后做离线时钟与联网校时、番茄钟与本地闹铃，最后接天气和可选小智。每次上板记录 SDK、工程、现象与对应提交。当前所有上板验收项均待执行。

工程需要区分三处边界。页面只管控件、导航和用户操作，时钟、番茄钟和响铃能在离开页面后继续工作，板级层统一管理面板、共享 I²C 和音频资源。首版先把屏幕亮度、跳过按钮、本地时间这几条调用走通，再根据真实复用需求增加接口。若以后使用合并镜像恢复出厂，整包从 `0x0` 写入会重置已有配置，先核对镜像版本和需保留的数据。[固件说明](../gift_for_jingjing_ESP32-S3-Touch-AMOLED-2.16/firmware/README_ZH.md)

### 外部资料

- 微雪官方的 [产品资料入口](https://docs.waveshare.net/ESP32-S3-Touch-AMOLED-2.16/)、[原理图与器件手册目录](https://docs.waveshare.net/ESP32-S3-Touch-AMOLED-2.16/Resources-And-Documents/)、[ESP-IDF 示例](https://docs.waveshare.net/ESP32-S3-Touch-AMOLED-2.16/ESP-IDF/)、[Arduino 示例](https://docs.waveshare.net/ESP32-S3-Touch-AMOLED-2.16/Arduino/) 和 [出厂使用说明](https://docs.waveshare.net/ESP32-S3-Touch-AMOLED-2.16/Instructions-For-Use/)。
- RTC 闹钟能力与驱动接口见 [NXP PCF85063A 手册 §7.5](https://www.nxp.com/docs/en/data-sheet/PCF85063A.pdf) 和 [微雪 RTC 组件 2.0.0](https://components.espressif.com/components/waveshare/pcf85063a/versions/2.0.0/readme)。
- 小智设备端源码、许可证、协议组件和微雪适配说明见 [上游项目](https://github.com/78/xiaozhi-esp32)、[MIT 许可证](https://github.com/78/xiaozhi-esp32/blob/main/LICENSE)、[乐鑫 esp_xiaozhi 0.1.1](https://components.espressif.com/components/espressif/esp_xiaozhi/versions/0.1.1/readme) 和 [微雪 AI 指南](https://docs.waveshare.net/ESP32-S3-Touch-AMOLED-2.16/ESP32-AI-Tutorials/)。
