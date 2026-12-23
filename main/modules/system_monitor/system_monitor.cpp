#include "modules/system_monitor/system_monitor.hpp"

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <new>

#include "esp_heap_caps.h"
#include "modules/log/log.hpp"
#include "esp_memory_utils.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#if configUSE_TRACE_FACILITY && configGENERATE_RUN_TIME_STATS && configTASKLIST_INCLUDE_COREID && \
    CONFIG_FREERTOS_RUN_TIME_STATS_USING_ESP_TIMER && configNUMBER_OF_CORES == 2
#include "esp_private/freertos_idf_additions_priv.h"
#define T_LUCKY_MONITOR_AVAILABLE 1
#else
#define T_LUCKY_MONITOR_AVAILABLE 0
#endif

namespace t_lucky {
namespace {

constexpr bool tEnableSystemMonitor = true;
constexpr const char *tTag = "TL:Monitor";

#if T_LUCKY_MONITOR_AVAILABLE
constexpr uint32_t tMonitorIntervalMs = 5000;
constexpr uint32_t tSampleDurationMs = 1000;
constexpr uint32_t tStackBytes = 4096;
constexpr UBaseType_t tPriority = 1;

using Counter = configRUN_TIME_COUNTER_TYPE;
using TaskName = char[configMAX_TASK_NAME_LEN];

// 两次快照各自持有名称副本，任务退出后仍可打印。
struct Snapshot {
  std::unique_ptr<TaskStatus_t[]> tasks;
  std::unique_ptr<TaskName[]> names;
  UBaseType_t count = 0;
  Counter time_us = 0;
};

bool collectTaskStats(Snapshot &sample) {
  // 1. 在堆上为快照留出余量，允许分配期间有新任务加入
  constexpr UBaseType_t tExtraTasks = 4;
  const auto capacity = uxTaskGetNumberOfTasks() + tExtraTasks;
  sample.tasks.reset(new (std::nothrow) TaskStatus_t[capacity]);
  sample.names.reset(new (std::nothrow) TaskName[capacity]);
  if (!sample.tasks || !sample.names) {
    TL_LOGW("Task snapshot allocation failed");
    return false;
  }

  // 2. 采集任务状态，趁任务仍在列表中复制名称
  // IDF 6.1 双核内核锁可重入。仅暂停本核调度无法防止另一核删除任务。
  prvTakeKernelLock();
  sample.count = uxTaskGetSystemState(sample.tasks.get(), capacity, &sample.time_us);
  for (UBaseType_t i = 0; i < sample.count; ++i) {
    auto &task = sample.tasks[i];
    std::memcpy(sample.names[i], task.pcTaskName, configMAX_TASK_NAME_LEN);
    task.pcTaskName = sample.names[i];
  }
  prvReleaseKernelLock();

  // 3. 快照容量不足时放弃本轮，下轮按最新任务数重新分配
  if (!sample.count) {
    TL_LOGW("Task snapshot capacity exceeded (%u)", unsigned(capacity));
    return false;
  }
  return true;
}

const char *stateName(eTaskState state) {
  switch (state) {
    case eRunning:   return "Running";
    case eReady:     return "Ready";
    case eBlocked:   return "Blocked";
    case eSuspended: return "Suspended";
    case eDeleted:   return "Deleted";
    default:         return "Unknown";
  }
}

void printTaskRow(const TaskStatus_t &task, const char *usage, const char *state) {
  // 亲和性不代表当前运行的核心。只判断栈地址所属区域，不解引用任务句柄。
  const char *core = task.xCoreID == tskNO_AFFINITY ? "Any" : (task.xCoreID == 0 ? "0" : "1");
  const char *stack = esp_ptr_internal(task.pxStackBase) ? "Internal" :
                      esp_ptr_external_ram(task.pxStackBase) ? "PSRAM" : "Unknown";
  std::printf("%-16.16s %4s %s %4u %7u %-9s %s\n", task.pcTaskName, core, usage,
              unsigned(task.uxCurrentPriority), unsigned(task.usStackHighWaterMark), state, stack);
}

TaskStatus_t *findTask(Snapshot &sample, UBaseType_t number) {
  for (UBaseType_t i = 0; i < sample.count; ++i) {
    if (sample.tasks[i].xTaskNumber == number) {
      return &sample.tasks[i];
    }
  }
  return nullptr;
}

void printTaskStats(Snapshot &before, const Snapshot &after) {
  // 1. 用无符号差值计算实际采样时长，排除零时长和异常长的采样
  const uint64_t elapsed_us = after.time_us - before.time_us;
  if (!elapsed_us || elapsed_us > UINT32_MAX) {
    TL_LOGW("Invalid sampling interval");
    return;
  }

  // 双核合计 100%，单个任务占满一核约为 50%。用 64 位整数计算百分比的百分之一。
  const uint64_t capacity_us = elapsed_us * configNUMBER_OF_CORES;
  std::printf("\n==================== Task Monitor (%u us) ====================\n",
              unsigned(elapsed_us));
  std::puts("Task             Core    Run(us)     CPU Prio  HWM(B) State     Stack");
  std::puts("-----------------------------------------------------------------------");

  // 2. 按创建编号匹配，避免列表重排或任务句柄复用导致误配
  for (UBaseType_t i = 0; i < after.count; ++i) {
    const auto &task = after.tasks[i];
    auto *old = findTask(before, task.xTaskNumber);
    if (!old) {
      printTaskRow(task, "       New       -", stateName(task.eCurrentState));
      continue;
    }

    old->pcTaskName = nullptr;  // 标记已匹配，名称内存仍由快照持有。
    const uint64_t run_us = task.ulRunTimeCounter - old->ulRunTimeCounter;
    char usage[32] = "         -       -";
    if (run_us <= UINT32_MAX) {
      const auto pct = (run_us * 10000 + capacity_us / 2) / capacity_us;
      std::snprintf(usage, sizeof(usage), "%10u %3u.%02u%%", unsigned(run_us),
                    unsigned(pct / 100), unsigned(pct % 100));
    }
    printTaskRow(task, usage, stateName(task.eCurrentState));
  }

  // 3. 补打采样期间消失的任务，缺少一端数据时不推算运行时间
  for (UBaseType_t i = 0; i < before.count; ++i) {
    const auto &task = before.tasks[i];
    if (task.pcTaskName) {
      printTaskRow(task, "         -       -", "Deleted");
    }
  }
}

void sampleTasks() {
  // 1. 获取起点快照，阻塞当前任务让出 CPU
  Snapshot before;
  if (!collectTaskStats(before)) {
    return;
  }
  vTaskDelay(pdMS_TO_TICKS(tSampleDurationMs));

  // 2. 获取终点快照并打印，退出函数时自动释放两份快照
  Snapshot after;
  if (collectTaskStats(after)) {
    printTaskStats(before, after);
  }
}

void printMemoryRow(const char *name, uint32_t caps) {
  // 1. 仅统计已注册的字节寻址堆，未初始化的 PSRAM 不显示
  const auto total = heap_caps_get_total_size(caps);
  if (!total) {
    return;
  }

  // 2. 一次查询空闲量、历史最低值和最大连续块，已用量包含堆管理开销
  multi_heap_info_t info{};
  heap_caps_get_info(&info, caps);
  std::printf("%-12s %8zu %8zu %8zu %10zu %10zu\n", name, total / 1024,
              (total - info.total_free_bytes) / 1024, info.total_free_bytes / 1024,
              info.minimum_free_bytes / 1024, info.largest_free_block / 1024);
}

void printMemoryInfo() {
  // 按物理位置区分两个堆，避免把 PSRAM 重复计入内部内存。
  std::puts("\n===================== Memory Monitor (KiB) ===================");
  std::puts("Memory          Total     Used     Free   Min Free    Largest");
  printMemoryRow("Internal RAM", MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  printMemoryRow("PSRAM", MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  std::puts("=============================================================\n");
}

// 创建后常驻至系统复位，独立采样，不访问 LVGL 或等待 UI 就绪。
void monitorTask(void *) {
  for (;;) {
    // 1. 采样任务，快照失败时仍输出内存信息
    sampleTasks();
    printMemoryInfo();

    // 2. 打印后再延时，正常周期约为 1 秒采样加 5 秒等待
    vTaskDelay(pdMS_TO_TICKS(tMonitorIntervalMs));
  }
}

#endif

}

void SystemMonitor::start() {
  // 1. 关闭监控时跳过启动
  if constexpr (!tEnableSystemMonitor) {
    TL_LOGI("Monitor disabled");
    return;
  }

#if T_LUCKY_MONITOR_AVAILABLE
  // 2. 防止并发或重复启动，创建失败时允许重试
  static std::atomic_flag started = ATOMIC_FLAG_INIT;
  if (started.test_and_set()) {
    return;
  }

  // 3. 创建不绑核的低优先级任务，ESP-IDF 的栈大小单位为字节
  if (xTaskCreate(monitorTask, "sys_monitor", tStackBytes, nullptr, tPriority, nullptr) != pdPASS) {
    started.clear();
    TL_LOGE("Failed to create sys_monitor");
  } else {
    TL_LOGI("sys_monitor started");
  }
#else
  TL_LOGW("Task statistics unavailable, monitor disabled");
#endif
}

}
