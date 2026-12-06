# T_lucky_2026 基线迁移清单

核对日期：2026-12-06。当前已完成资料承接、平台源码提取和静态结构检查，尚未配置、编译或上板。实际入口与调用约定见 [平台基线](platform-baseline.md)。

## 项目位置与资料来源

| 项目 | 当前约定与核对结果 |
| --- | --- |
| 新工程 | `/home/lsq/workplace/T_lucky_2026` |
| 源工程 | `/home/lsq/workplace/desk-buddy-main`；本地没有 `.git`，无法取得提交号或核对 Git diff |
| Git | 目标已初始化，分支 `main`，origin 为 <https://github.com/lanser647/T_lucky_2026.git>；本轮开始时无提交 |
| 原资料 | `/home/lsq/workplace/gift_for_jingjing_ESP32-S3-Touch-AMOLED-2.16`；原文件保留 |
| 当前项目记忆 | [AGENTS.md](../AGENTS.md)；已写入新位置、来源、Git、基线、业务边界及阶段约定 |
| 阅读参考 | [OTA 状态机](ota-state-machine-reference.md)、[LVGL 界面](lvgl-ui-reference.md)；保留历史阅读基线，修正旧工程源码链接 |

旧 AGENTS 中“从微雪 02 示例派生”的路线已替换为 Desk Buddy 提取路线。旧出厂工程的 Board Manager、兼容 BSP、12 行缓冲和小智依赖均为历史参考。

## 版本基线

依据是源目录的 [主组件清单](../../desk-buddy-main/main/idf_component.yml)、[dependencies.lock](../../desk-buddy-main/dependencies.lock)、`sdkconfig` 及对应组件目录。版本号是本地记录，未联网检查或升级。

| 项目 | 源主清单声明 | 锁文件记录／本地组件 |
| --- | --- | --- |
| ESP-IDF | `>=6.0.0` | `6.1.0`；生成的 sdkconfig 也标注 6.1.0 |
| LVGL | 由依赖引入 | `9.4.0` |
| 微雪 BSP | `waveshare/esp32_s3_touch_amoled_2_16 ^2.0.1` | `2.0.1` |
| LVGL 适配器 | `espressif/esp_lvgl_adapter 0.6.4` | `0.6.4` |
| AMOLED 驱动 | `espressif/esp_lcd_co5300 2.2.0` | `2.2.0` |
| 触摸驱动 | BSP 传递引入 | `waveshare/esp_lcd_touch_cst9217 2.0.0` |
| 触摸公共接口 | 传递引入 | `espressif/esp_lcd_touch 1.2.1` |
| 音频 Codec | BSP 传递引入 | `espressif/esp_codec_dev 1.5.11` |
| IMU 驱动 | `waveshare/qmi8658 *` | `2.0.2` |
| RTC、PMU | 无单独注册表组件 | 源服务直接用 ESP-IDF I²C 主机接口读写寄存器 |

迁移时将需要的直接依赖版本固定到当前记录，保留必要的传递依赖。源锁文件含完整 Brookesia 桌面依赖，不能原样作为裁剪后工程的有效锁文件；裁剪后的依赖解析与新锁文件生成留到构建阶段。

当前 BSP 是注册表 BSP 2.0.1，区别于旧微雪出厂工程里的同名兼容组件。LVGL 使用 `esp_lvgl_adapter`，不改用小可的 `esp_lvgl_port`。

## 源文件到目标模块的迁移决定

已按表中模块位置提取源码；第三方依赖以原样快照固定于 components。来源记录见 [source-provenance.json](source-provenance.json)。

| 范围 | 源码入口 | 迁移决定与拟定目标 |
| --- | --- | --- |
| 显示完整适配 | [display_service.cpp](../../desk-buddy-main/main/services/display_service.cpp)、[display_service.hpp](../../desk-buddy-main/main/services/display_service.hpp) | 以完整适配实现为基线，落在 `main/platform/display/`；包括面板、旋转、缓冲、中转、回调、触摸、亮度、屏幕电源及局部动画缓冲接口。基准测试接口另行判断，不移植原测试程序 |
| BSP | [微雪 BSP](../../desk-buddy-main/managed_components/waveshare__esp32_s3_touch_amoled_2_16) | 保留板级组件及依赖声明；沿用引脚、共享 I²C、触摸和音频接口，不并行启用另一套 BSP 显示入口 |
| LVGL、适配器、面板和触摸驱动 | [managed_components](../../desk-buddy-main/managed_components) 中上表对应组件 | 保留匹配版本和必要依赖；后续使用组件管理器还是本地固化需在实际提取时记录，不直接修改托管组件 |
| RTC | [clock_service.cpp](../../desk-buddy-main/main/services/clock_service.cpp)、[接口](../../desk-buddy-main/main/services/clock_service.hpp) | 拆出 PCF85063A 挂载、BCD 编解码、读写和时间有效性检查，拟入 `main/platform/rtc/`。时区、系统授时和业务时间策略由本项目明确；中文星期文案不属硬件接口 |
| 电源 | [power_service.cpp](../../desk-buddy-main/main/services/power_service.cpp)、[接口](../../desk-buddy-main/main/services/power_service.hpp) | 拆出 AXP2101 电池/充电/VBUS、ADC、PWR 键状态和关机能力，拟入 `main/platform/power/`。空闲超时、唤醒遮罩、菜单和自动调暗策略不整套复制 |
| 按键 | [button_service.cpp](../../desk-buddy-main/main/services/button_service.cpp)、[消抖逻辑](../../desk-buddy-main/components/desk_buddy_core/src/db_button_logic.cpp)、[消抖接口](../../desk-buddy-main/components/desk_buddy_core/include/db_button_logic.hpp) | 保留 GPIO 采样、消抖、长短按与必要事件传递，拟入 `main/platform/button/`。PWR 事件来自 PMU；不移植打开木鱼、设置等按键业务。避免为两份小文件引入整个 desk_buddy_core |
| 音频 | [sound_service.cpp](../../desk-buddy-main/main/services/sound_service.cpp)、[BSP 音频实现](../../desk-buddy-main/managed_components/waveshare__esp32_s3_touch_amoled_2_16/esp32_s3_touch_amoled_2_16.c) | 保留 I²S、ES8311 播放、音量、静音、功放控制和必要资源管理，拟入 `main/platform/audio/`；BSP 的 ES7210 采集接口作为硬件能力保留。木鱼/硬币等音效合成和 SoundEffect 业务不复制；麦克风链路另待验证 |
| IMU | [motion_service.cpp](../../desk-buddy-main/main/services/motion_service.cpp)、[QMI8658 驱动](../../desk-buddy-main/managed_components/waveshare__qmi8658) | 保留初始化、量程/采样率设置、就绪查询及传感器读取，拟入 `main/platform/imu/`；摇一摇算法、灵敏度设置和应用回调由本项目按需编写 |
| 启动和配置 | [main.cpp](../../desk-buddy-main/main/main.cpp)、[根 CMake](../../desk-buddy-main/CMakeLists.txt)、[主 CMake](../../desk-buddy-main/main/CMakeLists.txt)、[sdkconfig.defaults](../../desk-buddy-main/sdkconfig.defaults) | 提取硬件启动顺序和必要配置，后续重建精简入口及依赖。原 main 含桌面、存储和网络业务，不能整份复制；不复制其 SDK 编译缓存 |
| 许可证与来源 | [LICENSE](../../desk-buddy-main/LICENSE)、[THIRD_PARTY.md](../../desk-buddy-main/docs/THIRD_PARTY.md) 及组件随包许可证 | 源码提取时一并保留适用的许可证、版权及来源；记录修改过的来源文件，第三方源码不作无关重排 |

## 完整显示路径：不可遗漏的部分

源入口是 `startDisplay(touch_input)`，实际没有调用 BSP 默认的 `bsp_display_start()`。从 [显示实现](../../desk-buddy-main/main/services/display_service.cpp) 核对到的顺序如下：

1. `esp_lv_adapter_init()` 初始化 LVGL 适配器，设置 12 KiB 任务栈。
2. `createPanel()` 建 SPI2 QSPI 总线和面板 IO，使用 40 MHz、RGB565 与本地初始化表创建 CO5300，并复位、初始化。
3. 关闭适配器自动注册的默认 IDF 显示回调，注册 480 × 480 显示；初始内部 DMA 绘图缓冲高度为 30 行、单缓冲配置。
4. `alignPanelArea()` 将更新区域对齐到偶数边界；注册自定义 `drawStagedRegion()` 和 `onColorTransferDone()`。
5. 尝试分配 460800 字节 PSRAM 绘图缓冲，配合内部 DMA 中转；保留第二中转缓冲或 PSRAM 分配失败时的原有降级路径。
6. `drawStagedRegion()` 经 `copyRotatedPanelRows()` 旋转并分块复制像素，再调用 `esp_lcd_panel_draw_bitmap()`；计数器统计本次各块传输。
7. 面板传输完成中断经 `onColorTransferDone()`，仅在最后一块完成时调用 `esp_lv_adapter_display_notify_color_trans_done_from_isr()` 通知适配器。
8. `bsp_touch_new()` 取得共享 I²C 并创建触摸设备；保留 `swap_xy=true`、`mirror_y=true`，注册输入设备后 `esp_lv_adapter_start()`。

配套保留 `waitForQueuedPanelTransfers()`、`setDisplayBrightness()`、`setDisplayPower()`、`setDisplayAnimationRegion()`。显示由自建面板句柄管理，亮度使用同一 IO 发送命令，不能随意替换成依赖 BSP 私有面板句柄的亮度调用。

后续从其他任务操作 LVGL 控件时使用适配器的锁或既定 GUI 投递方式；暂停、恢复、关屏与异步传输的时序随显示适配一起核对。保留初始化表中的 TE 指令不等于已经实现 TE 引脚同步，不能据此宣称无撕裂。

### 必要硬件接口

以下来自当前 BSP 头文件及 Desk Buddy 服务，地址均为 7 位 I²C 地址。

| 接口 | 当前映射／约束 |
| --- | --- |
| 共享 I²C | SDA GPIO15、SCL GPIO14，`bsp_i2c_get_handle()` 取得同一个 BSP 总线句柄；RTC、PMU、IMU 不另建同端口总线 |
| AMOLED | SPI2；D0–D3 GPIO4/5/6/7，CLK38、CS12、RST39；480 × 480、RGB565 |
| 触摸 | CST9217 驱动；RST40、INT11；方向变换与显示旋转成对保留 |
| RTC | PCF85063A `0x51`；源服务以 2000 年为年份基准，初始化设置 `CST-8`，写回按本地日期时间处理。若改为 RTC 存 UTC，须成对调整读写与系统授时 |
| 电源 | AXP2101 `0x34`；短/长 PWR 事件从 PMU 状态寄存器读取并清除，不当作普通 GPIO 按键 |
| GPIO 按键 | BOOT GPIO0、KEY GPIO18，上拉、低电平按下；源采样周期 20 ms、消抖 25 ms、长按 1500 ms |
| 音频 | MCLK42、BCLK9、WS45、播放 DOUT8、采集 DIN10、功放46；源 SoundService 播放使用 16 kHz / 16 bit / 双声道 |
| IMU | QMI8658 地址使用 `QMI8658_ADDRESS_HIGH`（0x6B）；源服务设置加速度 ±8g、125 Hz，任务每 20 ms 轮询，输出加速度单位 m/s² |

## 必要依赖与配置的裁剪边界

- BSP 与适配器的传递依赖必须同时核对其 `idf_component.yml` 和 CMake。即使业务不用某个功能，组件当前声明的依赖也不能直接删目录。适配器还声明 button、knob、esp_lv_decoder、esp_lv_fs、FreeType 等依赖；BSP 还涉及 panel IO additions、Codec、USB 等依赖。
- 保留 ESP32-S3、16 MB Flash、八线 PSRAM、内存分配与缓存、LVGL/FreeRTOS 及 USB Serial/JTAG 等必要配置；源 Wi-Fi 调优、SNTP 和 Brookesia 配置按裁剪后依赖再处理。不能把 sdkconfig.defaults 中所有项都当作硬件必需项。
- 不移植 Brookesia System Core、HAL、桌面注册、Desk Buddy 应用、原 UI 字体/图标/文案，以及 `desk_buddy_core` 中的游戏、抽签和业务算法。
- 本轮不提取 Wi-Fi、配网、网络校时、LittleFS 业务存储和 microSD 功能。BSP 自身声明/实现所需的文件系统依赖仍随 BSP 保留。
- 源分区表为 6 MiB factory 应用及 1 MiB LittleFS 等分区；本工程后续按实际功能建立自己的分区表，本轮不声称支持双分区 OTA。
- 不复制源 `build/`、生成的 sdkconfig 或原有二进制。源构建缓存记录的工程路径仍指向旧礼物目录下的 `desk-buddy-main`，不能用于新工程验证。

## 提取前静态核对记录（历史）

- 已读取源入口、组件清单、锁文件、CMake、默认配置、完整显示实现及 RTC/PMU/按键/音频/IMU 服务，确认上述保留与拆取边界。
- 已在当前适配器头文件中找到 `esp_lv_adapter_set_draw_bitmap_callbacks()`、`esp_lv_adapter_set_default_display_idf_callback_registration_enabled()`、`esp_lv_adapter_display_notify_color_trans_done_from_isr()`；这些是显示适配需要的接口。
- 对 BSP、LVGL、适配器、CO5300、触摸驱动、触摸公共层、Codec、QMI8658 共 8 个组件逐文件核对随包 `CHECKSUMS.json`：4844 个清单条目均匹配。该检查证明本地文件与随包清单一致，不是联网验签或构建验证，也不覆盖清单外额外文件。
- 已复制 AGENTS 和两份参考笔记，原始三份文件保持不变；目标新增迁移清单。旧资料中的本地源码链接改为从新目录可达的路径，仍指向原资料或小可源码，没有假定源码已迁入。
- 当前目标仅有文档，不具备构建入口；未做依赖求解、编译、最小页面、烧录或板上功能测试。

### 源快照识别

源目录没有 Git 元数据，先记录以下 SHA-256。开始实际提取前重新比较；如有变化，重读对应文件再更新清单。

| 源相对路径 | SHA-256 |
| --- | --- |
| `main/services/display_service.cpp` | `fd93cd8ab8f19da35d2ed2f69a63c02cc86afae18914df8b7d9127c97de110ea` |
| `main/services/display_service.hpp` | `c9194053d5f0fe2df7ceb20019c399a48068abbf412383e8de3d15855d05d7f6` |
| `main/idf_component.yml` | `a857e65120aef3e49e520f98b8f4fc9d9376f90b6863352944863a227eaa7380` |
| `dependencies.lock` | `f61d9eb25d0ead166759da844410398f393ded302a3f70a736427bc80a61a394` |
| `sdkconfig.defaults` | `2b0bae585032a9c8fe620d6a57fc8ef1a7db1d59000f6f90ecebefd7121a03b5` |

## 后续工作状态

- [x] 承接 AGENTS 和两份参考笔记，保留原文件。
- [x] 更新工程位置、Git 信息、Desk Buddy 基线和工作范围。
- [x] 核对显示完整路径、版本、硬件接口与依赖边界。
- [x] 实际提取驱动、BSP、LVGL 适配及硬件接口，保留来源与许可证。
- [x] 建立目标 CMake、组件清单和必要配置，对迁入结果再做 include、文件路径、依赖和业务残留静态检查。
- [ ] 使用匹配的 ESP-IDF 环境解析依赖并构建，记录新锁文件。
- [ ] 编写最小页面，验证显示、颜色、旋转、触摸及 GUI 锁。
- [ ] 上板逐项验证 RTC、PMU、电源按键、GPIO 按键、音频及 IMU。
- [ ] 编写自己的礼物页面与功能。

完成资料承接不等于完成可运行基线；构建和实板现象必须在相应阶段另行记录。

## 2026-12-06 提取完成记录

- 显示适配保留源算法及完整路径，改项目命名空间、include 和来源标记，去掉原设备 smoke/benchmark 分支。
- 第三方闭包共 22 个本地组件，包含 LVGL、微雪 BSP、适配器、显示/触摸/音频/IMU 驱动及必需传递依赖。6863 个随包校验条目检查通过，未修改组件实现。
- RTC/PMU 拆除桌面策略，GPIO 按键改为显式轮询，音频提供同步 PCM 接口，IMU 提供原始采样接口；未创建后台任务、业务回调或礼物页面。
- 已建立根/主 CMake、IDF 6.1.0 约束、精简 sdkconfig.defaults 与 factory 分区表；未复制源 LittleFS 分区和构建缓存。组件版本以本地快照和来源记录固定，尚无新工程锁文件。
- `python3 tools/check_baseline.py` 通过：组件校验、8 个工程源文件登记、项目局部头文件及旧业务残留检查通过。该检查不验证编译类型、链接、运行时序或硬件行为。
- 当前 main/main.cpp 为空，尚无 app_main。后续先构建，再添加最小页面与外设初始化，上板逐项验收。未 commit/push。
