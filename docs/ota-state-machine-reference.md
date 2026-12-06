# 从 PA-Sleep_K-Lite 的 OTA 学状态机

> 2026-12-06 迁入 T_lucky_2026。本笔记保留 2026-11-20 的源码阅读结论；小可链接仍指向 PA-Sleep_K-Lite，原礼物示例及出厂源码链接指向保留的旧目录。当前基线已改为提取 Desk Buddy，版本及迁移范围以 [迁移清单](baseline-migration-checklist.md) 为准。文中旧示例路线、计时核心和分区表均为参考，尚未迁入新工程。

阅读基线为 2026-11-20 的 `feature/ota_test_rollback1119`，提交 `75047d79b`。下文对 PA-Sleep_K-Lite 的判断来自本地源码与工作区配置。该仓库的 `partitions.csv` 已有未提交修改。本次只读分析，未编译或上板。

## 从哪几个函数读起

先读 `Ota::run()`。它执行当前阶段，保存下一阶段，再按结果继续或重启。接着看一个具体阶段，例如 `runUpdateFirmware()`。等需要回答“具体怎么写入固件”时，再读 `flashFirmware()`。

下表的源码链接指向本机 PA-Sleep_K-Lite；行号是上述历史提交的阅读定位，当前文件可能已变化。

| 想弄懂的问题 | 源码位置 | 阅读要点 |
| --- | --- | --- |
| 谁能发起升级，重启后谁接手 | [iot_client_mqtt_handlers.cpp](../../PA-Sleep_K-Lite/k_core/iot_client/iot_client_mqtt_handlers.cpp) 第 724 行，[k_factory_test.cpp](../../PA-Sleep_K-Lite/factory_test/k_factory_test.cpp) 第 456 行，[main.cpp](../../PA-Sleep_K-Lite/main/main.cpp) 第 43 行，[ota_lite.cpp](../../PA-Sleep_K-Lite/main/modules/ota_lite.cpp) 第 22 行 | MQTT 和工厂串口最终都调用 `handleOtaCommand()`。正常产品启动先做 `bootCheck()`，命中 OTA 模式后启动轻量界面、网络和 OTA 任务，跳过常规音频与业务启动流程 |
| 阶段、数据和返回结果各代表什么 | [ota.hpp](../../PA-Sleep_K-Lite/k_core/iot_client/ota/ota.hpp) 的 `OtaStage`、`OtaPlan`、`StageResult`、`OtaFailCode` | 阶段表示下一步该做什么。计划包含目标组件、各自是否要更新以及失败发生在哪一步。阶段函数返回下一阶段和是否重启，具体错误原因另行记录 |
| 谁决定走哪一条路 | [ota.cpp](../../PA-Sleep_K-Lite/k_core/iot_client/ota/ota.cpp) 第 795 行 `run()`、第 767 行 `runStage()`、第 726 行 `transitionTo()` | 一个主任务串行推进，`switch` 派发到各个阶段函数。`REPORT` 在循环退出后处理。仓库另有通用 `StateMachine` 工具和负责图标、提示的 `SystemStateManager`。OTA 的调度直接写在本文件中 |
| 一次阶段转换会操作哪些设备 | [ota_operations.cpp](../../PA-Sleep_K-Lite/k_core/iot_client/ota/ota_operations.cpp) 的 `loadPlan()`、`savePlan()`、`flashFirmware()`、`restoreResources()`。通用操作见 [http_download.cpp](../../PA-Sleep_K-Lite/k_core/utils/http/http_download.cpp)、[temporary_task_on_ram.cpp](../../PA-Sleep_K-Lite/k_core/utils/task/temporary_task_on_ram.cpp) | 编排文件可以直接读出业务顺序。HTTP 分块读取、文件同步、Flash 写入和资源恢复各有具体实现。涉及固件写入的步骤交给内部 RAM 栈上的临时任务，主流程等它返回结果 |
| 进度文字和百分比从哪里来 | [ota_screen.cpp](../../PA-Sleep_K-Lite/k_core/k_speaker/k_face/screen_display/ota_screen.cpp) 的 `loadOTAScreen()`、`setOTAProgress()`、`updateOTAStatus()` | `OtaStatus` 表示屏幕文案。页面每秒读取进度，数值变化才刷新控件。当前业务代码仍直接调用 `Face`，因此它是区分业务状态与显示状态的参考，界面依赖也能继续简化 |

**细看一次资源下载，就能看出代码为何好读。** `runDownloadResource()` 按清单遍历音频、表情和模型，决定哪些资源要下。`downloadComponent()` 管一个资源最多尝试三次，`downloadOnce()` 只做一次下载并区分网络、写卡和校验错误。上层拿到具体原因后决定进入 `FAIL`。改重试次数、改下载方法、改失败后的去向，各有一个明确的位置。这种拆法也适合以后写天气获取。

## 一次升级实际经过哪些阶段

命令入口先检查升级是否已在进行和电量是否允许。当前规则是正在充电，或电量严格大于 60%。接受后保存原固件分区、清理旧计划、写入 OTA 标志，再安排重启。进入 OTA 模式后，每次都从 `IDLE` 读计划。已有有效计划就恢复记录的阶段，新计划才查询版本。下面是新计划的分支，另画出一次校验失败作为例子。

```mermaid
flowchart TD
    A["IDLE"] -->|需要更新| B["DOWNLOAD_RESOURCE"]
    A -->|已经是最新| R["REPORT"]
    B --> C["UPDATE_FIRMWARE"]
    C -->|已写固件并重启| D["FIRMWARE_BOOT_CHECK"]
    C -->|无需更新固件| P["CHECK_PARTITION"]
    D -->|分区和版本正确| E["CHECK_FUNCTION"]
    D -->|校验失败| F["FAIL"]
    E --> P
    P -->|当前新计划| I["INSTALL_RESOURCE"]
    P -.->|分区表需要更新| U["UPDATE_PARTITION"]
    U -->|重启| V["PARTITION_BOOT_CHECK"]
    V --> I
    I -->|成功| R
    F -->|切回原固件后重启复查| F
    F -->|恢复流程结束| R
```

- **下载和安装有不同的完成条件。** 资源按计划先下载到 SD 卡，固件则在 `UPDATE_FIRMWARE` 中边下载边写另一 OTA 应用分区。固件启动后先核对运行分区和目标版本，再检查 Wi-Fi、鉴权和 SD 读写。资源安装前有备份，安装完成后更新资源版本记录。
- **图中的分区表分支有启用条件。** 当前 `ota_operations.cpp` 的 `kPartitionTableEnabled` 为 `false`，新计划通常从 `CHECK_PARTITION` 直接进入 `INSTALL_RESOURCE`。只更新资源时，连新固件的启动及功能检查也一起跳过。
- **失败需要保留发生地点。** 多个阶段都可进入 `FAIL`。下载失败与已经开始换资源后的失败需要不同的恢复动作。`failed_stage` 用来决定是否恢复资源和旧分区表，随后再检查固件是否需要切回原分区。当前本机 `sdkconfig` 未启用 bootloader 自动回滚，这里看到的是应用代码主动选择原启动分区的路径。

## 为什么重启之后还能接着做

| 保存位置 | 回答的问题 | 源码行为 |
| --- | --- | --- |
| NVS 的 `ota_flag`、`ota_src_part` | 这次开机走哪种模式？需要回退到哪个应用分区？ | `ota_flag` 也用来计数。留在 OTA 模式时开机递增，在保存新的阶段后尝试重置为 1。连续重启超限会转入恢复，再超限还有退出兜底 |
| SD 卡的 `ota_plan.json` | 中断前约定从哪里恢复？有哪些组件要更新？ | 阶段按名字保存。先同步写临时文件，再移除旧文件并改名。正式文件缺失时尝试恢复完整临时文件。正式文件损坏与没有计划是两条处理路径。恢复粒度是阶段，下载中断仍可能重新下载该阶段的文件 |
| NVS 的 `ota_result` | 本地已经得出的结果是否还要上报？ | 结束时尝试发布，未发布则保留，回到普通模式后 MQTT 重连会再试。代码在本地发布接口返回成功时清标记，未等待服务端业务确认 |

**最值得细读的例子是 `runUpdateFirmware()` 第 382 行。** 固件写完后，先把 `FIRMWARE_BOOT_CHECK` 存入计划，再切换下次启动分区，最后请求重启。重启后的检查同时看“实际运行在哪个分区”和“实际运行什么版本”。如果计划写好了、启动分区还没切就掉电，下次仍从原分区启动时，检查会进入 `FAIL`。这个顺序解释了为什么“固件已写入”和“新固件可用”要分成两个状态。

**这份测试分支还留下了一个可对照的边界。** `runInstallResource()` 在更新资源版本后固定等待 5 分钟，这是当前提交增加的测试等待。随后清理下载和备份，返回 `REPORT`，外层才保存 `REPORT`。若清理后、阶段保存前断电，旧计划可能仍指向安装阶段，而下载包已被删除。以后设计类似流程时，可以先可靠保存“已完成”，再执行可重复的清理。这一处是源码推演，尚无本轮实板结果。

## 在桌面礼物里怎么用

| 功能 | 建议的写法 | 可检查的行为 |
| --- | --- | --- |
| 生日祝福 | 区分“本次跳过”和“以后开机显示祝福”两个动作。前者切页，后者才改 NVS。这个功能用一个设置值和一个开机判断就够了 | 跳过后重启，祝福仍出现。在设置里关闭后重启，直接进主页 |
| 番茄钟 | 专注或休息表示计时阶段，运行或暂停表示计时状态，当前显示哪个页面单独管理。到期由计时服务更新阶段并通知提醒。现有 `expire_cb` 和 `finished_seq` 已经提供了起点 | 设 5 秒后回主页，到期只提醒一次。再进番茄钟页面看到下一阶段，同一条提醒不重播 |
| 闹钟 | 保存启用开关、时间和重复规则。触发、播放、停止由闹钟服务处理。页面只发“保存”或“停止”请求，响铃完成条件可以单独验证 | 设一分钟后的闹钟并切到别页，仍能响铃。在提醒上点停止，扬声器释放，该次闹钟不再重复触发 |

礼物仓库的 [番茄钟计时核心](../../gift_for_jingjing_ESP32-S3-Touch-AMOLED-2.16/firmware/brookesia/components/Pomodoro/pomodoro_timer.c) 和 [LVGL 页面](../../gift_for_jingjing_ESP32-S3-Touch-AMOLED-2.16/firmware/brookesia/components/Pomodoro/Pomodoro.cpp) 可以直接对照学习。先从“计时已经结束、此时人在主页”这个场景画出状态和事件，再决定是否需要任务、持久化或额外的类。PA 的双 OTA 应用分区、SD 计划文件和资源回滚属于它的升级需求。旧礼物仓库的 [10 月出厂分区表](../../gift_for_jingjing_ESP32-S3-Touch-AMOLED-2.16/firmware/brookesia/partitions.csv) 只有一个 `factory` 应用分区，沿用状态机写法不需要改变它。
