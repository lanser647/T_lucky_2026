# 平台基线阅读入口

2026-12-06 已完成源码提取和静态结构检查，尚未配置、编译或上板。`main/main.cpp` 当前为空，尚无 app_main；后续补启动逻辑。当前接口不提供通用停止/销毁流程，按一次上电初始化、常驻使用设计；不要循环启动显示。

| 模块 | 本工程入口 | 后续如何调用 |
| --- | --- | --- |
| 显示 | [display_service.cpp](../main/platform/display/display_service.cpp) | `t_lucky::startDisplay(touch_input)`；保留源旋转、缓冲、DMA 传输计数及 ISR 完成通知，删除原设备基准测试分支 |
| 总线 | [BSP](../components/waveshare__esp32_s3_touch_amoled_2_16) | 显示触摸建立 I²C 后，`bsp_i2c_get_handle()` 取得共享句柄；不重新创建同一总线 |
| RTC | [clock_service.hpp](../main/platform/rtc/clock_service.hpp) | `ClockService::instance().init(bus)` → `readRtc()` / `writeRtc()`；有效年份沿源实现为 2024–2099，读操作返回成功不代表日期有效，还需检查 `DateTime::valid` |
| PMU | [power_service.hpp](../main/platform/power/power_service.hpp) | `init(bus)` → 定期 `pollPmu()` 取快照；`pollPowerKey()` 读取并清除 PWR 事件；显式调用才关机或重启 |
| GPIO 按键 | [button_input.hpp](../main/platform/button/button_input.hpp) | 常驻 `ButtonInput` 对象，`init()` 后每 20 ms 用单调毫秒时间分别调用 `sample(Boot/Key, now_ms)`；直接返回长短按事件 |
| 音频 | [audio_output.hpp](../main/platform/audio/audio_output.hpp) | `AudioOutput::instance().init(volume)` 默认静音，显式取消静音后 `write()` 阻塞写 PCM；样本数为交错双声道 int16 元素数，必须为偶数 |
| 麦克风 | [BSP 音频接口](../components/waveshare__esp32_s3_touch_amoled_2_16/include/bsp/esp32_s3_touch_amoled_2_16.h) | 保留 ES7210 初始化能力，暂未添加录音任务、音频算法或回声参考路径；收发格式与资源共享待实板核对 |
| IMU | [imu_input.hpp](../main/platform/imu/imu_input.hpp) | `initImu(bus)` → 每 20 ms 按需 `readImu(out)`；无新数据或通信失败返回 false，调用方不要使用旧输出当作新样本 |

显示下一站：`startDisplay` → `createPanel`、注册显示与自定义回调 → 安装绘图/中转缓冲 → `bsp_touch_new` → 注册触摸 → 启动适配器。刷新时从 `drawStagedRegion` 进入旋转/分块写屏，最后一块 DMA 完成后通知适配器。

后续创建页面时，使用 `esp_lv_adapter_lock()` / `esp_lv_adapter_unlock()` 保护 GUI 操作；亮度与电源指令也从已序列化的显示控制路径调用。关屏先暂停适配器，再调用屏幕电源接口。首次验证按源路径核对恢复顺序和触摸方向。

RTC 只保存原始日历：此次移除源 ClockService 的 TZ、系统授时及中文星期文本。本工程未来需统一决定 RTC 存本地时间还是 UTC，并成对实现写入/读取转换。当前没有偷偷设置系统时间。

PMU、电池缓存、RTC、按键对象、音频与 IMU 接口均由单个调用者串行操作；未创建后台采样或业务任务。跨任务交接快照或事件由后续调度层实现。PMU 读取失败可能保留旧电池快照，不能仅凭缓存判断本次采集成功。

与源硬件逻辑的改动包括：RTC 写入前校验日期、计算星期；RTC/PMU 失败挂载清理；IMU 初始化失败清理；音频增加 PCM 长度检查。显示算法与降级路径按源保留，初始化失败的完整回收尚未扩展，运行稳定性待构建和实板验证。

## 检查与后续验证

在工程根目录执行 `python3 tools/check_baseline.py`，只验证文件、组件校验清单、CMake 源文件、局部 include 和业务边界，不配置或编译 SDK。脚本只依赖 Python 标准库。

后续使用 ESP-IDF 6.1.0 环境，先解析组件依赖和构建，再编写最小页面，上板验证 RGB、坐标、旋转、触摸、亮度、休眠与唤醒；硬件接口逐项启用。不能将此脚本通过当作编译或功能通过。
