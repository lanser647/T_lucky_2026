// Derived from Desk Buddy, Copyright 2026 Wulu, Apache-2.0.
// Modified 2026-12-06 for T_lucky_2026 hardware baseline.
#include "platform/display/display_service.hpp"

#include <algorithm>
#include <atomic>
#include <cstring>
#include <iterator>

#include "bsp/esp-bsp.h"
#include "bsp/touch.h"
#include "esp_attr.h"
#include "esp_check.h"
#include "esp_heap_caps.h"
#include "esp_lcd_co5300.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lv_adapter.h"
#include "esp_memory_utils.h"
#include "modules/log/log.hpp"

namespace t_lucky {

namespace {

constexpr const char *tTag = "TL:Display";
// 按 30 行像素计算内部 DMA 缓冲区大小。
constexpr int kDrawLines = 30;
constexpr size_t kPixelBytes = BSP_LCD_BITS_PER_PIXEL / 8;
constexpr size_t kDmaBytes = BSP_LCD_H_RES * kDrawLines * kPixelBytes;
constexpr size_t kFallbackDrawBytes = BSP_LCD_H_RES * ((kDrawLines / 2) & ~1) * kPixelBytes;
constexpr size_t kAnimationDmaBytes = 170 * 170 * kPixelBytes;
constexpr size_t kFrameBytes = BSP_LCD_H_RES * BSP_LCD_V_RES * kPixelBytes;
constexpr size_t kDmaAlignment = 64;
// CO5300 datasheet section 6.4.1 requires a write clock period of at least 20 ns.
constexpr int kPanelClockHz = 40 * 1000 * 1000;
lv_draw_buf_t psram_buffers[2]{};

// 绘制回调和传输完成中断共用的面板、缓冲区和计数器。
struct TransferState {
    esp_lcd_panel_io_handle_t io = nullptr;
    esp_lcd_panel_handle_t panel = nullptr;
    esp_lcd_touch_handle_t touch = nullptr;
    lv_display_t *display = nullptr;
    lv_draw_buf_t *dma_buffer = nullptr;
    void *staging[2]{};
    void *animation_buffer = nullptr;
    lv_area_t animation_area{0, 0, -1, -1};
    uint8_t rotation = 0;
    // 本次刷新尚未完成的分片数，最后一片完成后才通知 LVGL。
    std::atomic<int> pending_transfers{0};
};

TransferState transfer;


void alignPanelArea(lv_area_t *area, void *)
{
    // Match the Waveshare BSP's CO5300 rounding to two-pixel boundaries.
    area->x1 &= ~1;
    area->y1 &= ~1;
    area->x2 |= 1;
    area->y2 |= 1;
}

// CO5300 register sequence from waveshare/esp32_s3_touch_amoled_2_16 (Apache-2.0).
const co5300_lcd_init_cmd_t kPanelInitCommands[] = {
    {0x11, "\x00", 0, 600},
    {0xFE, "\x20", 1, 0},
    {0x19, "\x10", 1, 0},
    {0x1C, "\xA0", 1, 0},
    {0xFE, "\x00", 1, 0},
    {0xC4, "\x80", 1, 0},
    {0x3A, "\x55", 1, 0},
    {0x35, "\x00", 1, 0},
    {0x53, "\x20", 1, 0},
    {0x51, "\x00", 1, 0},
    {0x63, "\xFF", 1, 0},
    {0x2A, "\x00\x00\x01\xDF", 4, 0},
    {0x2B, "\x00\x00\x01\xDF", 4, 0},
    {0x36, "\x00", 1, 0},
};

esp_err_t createPanel(esp_lcd_panel_handle_t &panel, esp_lcd_panel_io_handle_t &io)
{
    // 1. 配置四线 QSPI 总线并启用 DMA
    spi_bus_config_t bus{};
    bus.data0_io_num = BSP_LCD_DATA0;
    bus.data1_io_num = BSP_LCD_DATA1;
    bus.sclk_io_num = BSP_LCD_PCLK;
    bus.data2_io_num = BSP_LCD_DATA2;
    bus.data3_io_num = BSP_LCD_DATA3;
    bus.data4_io_num = -1;
    bus.data5_io_num = -1;
    bus.data6_io_num = -1;
    bus.data7_io_num = -1;
    bus.max_transfer_sz = kAnimationDmaBytes;
    ESP_RETURN_ON_ERROR(spi_bus_initialize(BSP_LCD_SPI_NUM, &bus, SPI_DMA_CH_AUTO), tTag, "QSPI bus");

    // 2. 创建面板通信接口，设置时钟和命令格式
    esp_lcd_panel_io_spi_config_t io_config{};
    io_config.cs_gpio_num = BSP_LCD_CS;
    io_config.dc_gpio_num = GPIO_NUM_NC;
    io_config.pclk_hz = kPanelClockHz;
    io_config.trans_queue_depth = 3;
    io_config.lcd_cmd_bits = 32;
    io_config.lcd_param_bits = 8;
    io_config.flags.quad_mode = true;
    ESP_RETURN_ON_ERROR(esp_lcd_new_panel_io_spi(static_cast<esp_lcd_spi_bus_handle_t>(BSP_LCD_SPI_NUM),
                                                 &io_config, &io), tTag, "panel IO");

    // 3. 加载 CO5300 初始化指令表并创建面板
    co5300_vendor_config_t vendor{};
    vendor.init_cmds = kPanelInitCommands;
    vendor.init_cmds_size = std::size(kPanelInitCommands);
    vendor.flags.use_qspi_interface = 1;
    esp_lcd_panel_dev_config_t panel_config{};
    panel_config.reset_gpio_num = BSP_LCD_RST;
    panel_config.rgb_ele_order = LCD_RGB_ELEMENT_ORDER_RGB;
    panel_config.bits_per_pixel = BSP_LCD_BITS_PER_PIXEL;
    panel_config.vendor_config = &vendor;
    ESP_RETURN_ON_ERROR(esp_lcd_new_panel_co5300(io, &panel_config, &panel), tTag, "CO5300 panel");

    // 4. 复位面板并执行初始化指令
    ESP_RETURN_ON_ERROR(esp_lcd_panel_reset(panel), tTag, "panel reset");
    return esp_lcd_panel_init(panel);
}

esp_err_t waitForQueuedPanelTransfers(esp_lcd_panel_io_handle_t io)
{
    // ESP-IDF drains queued color transfers even when command -1 skips command transmission.
    return esp_lcd_panel_io_tx_param(io, -1, nullptr, 0);
}

int installPsramBuffers(lv_display_t *display)
{
    // 1. 在 PSRAM 中申请双帧像素空间（内存不足时自动降级为单缓冲）
    int count = 0;
    for (int i = 0; i < 2; ++i) {
        auto *memory = heap_caps_aligned_alloc(kDmaAlignment, kFrameBytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (!memory) {
            break;
        }
        if (lv_draw_buf_init(&psram_buffers[i], BSP_LCD_H_RES, BSP_LCD_V_RES, LV_COLOR_FORMAT_RGB565,
                             LV_STRIDE_AUTO, memory, kFrameBytes) != LV_RESULT_OK) {
            heap_caps_free(memory);
            psram_buffers[i] = {};
            break;
        }
        ++count;
    }
    if (count == 0) {
        return 0;
    }

    // 2. 将 LVGL 绘图缓冲区切换到 PSRAM，双缓冲可与尾部 DMA 重叠渲染
    lv_display_set_draw_buffers(display, &psram_buffers[0], count > 1 ? &psram_buffers[1] : nullptr);
    return count;
}

// 每片像素传输完成时进入中断，仅最后一片触发刷新完成通知。
bool IRAM_ATTR onColorTransferDone(esp_lcd_panel_io_handle_t, esp_lcd_panel_io_event_data_t *, void *context)
{
    auto &state = *static_cast<TransferState *>(context);
    return state.pending_transfers.fetch_sub(1, std::memory_order_acq_rel) == 1 &&
           esp_lv_adapter_display_notify_color_trans_done_from_isr(state.display);
}

esp_err_t writePanelRegion(esp_lcd_panel_handle_t panel, int x1, int y1, int x2, int y2, const void *pixels)
{
    return esp_lcd_panel_draw_bitmap(panel, x1, y1, x2, y2, pixels);
}

// 按当前逻辑方向（0/1/2/3 -> 0°/90°/180°/270°）将源区域切片复制到面板缓冲。
void copyRotatedSlice(uint16_t *target, const uint16_t *source, int source_width,
                      uint8_t rotation, int x1, int y1, int x2, int y2,
                      int slice_start, int slice_end)
{
    static_assert(sizeof(*source) == kPixelBytes);
    if (rotation == 0) {
        const int panel_width = y2 - y1;
        const int panel_rows = slice_end - slice_start;
        const auto *col_base = source + (slice_start - x1);
        for (int panel_x = 0; panel_x < panel_width; ++panel_x) {
            const auto *source_row = col_base + panel_x * source_width;
            for (int panel_y = 0; panel_y < panel_rows; ++panel_y) {
                target[panel_y * panel_width + panel_x] = source_row[panel_rows - 1 - panel_y];
            }
        }
    } else if (rotation == 1) {
        const int panel_width = x2 - x1;
        const int panel_rows = slice_end - slice_start;
        for (int panel_y = 0; panel_y < panel_rows; ++panel_y) {
            const auto *source_row = source + (slice_start - y1 + panel_y) * source_width;
            std::memcpy(target + panel_y * panel_width, source_row, panel_width * kPixelBytes);
        }
    } else if (rotation == 2) {
        const int panel_width = y2 - y1;
        const int panel_rows = slice_end - slice_start;
        const auto *col_base = source + (slice_start - x1);
        for (int panel_x = 0; panel_x < panel_width; ++panel_x) {
            const auto *source_row = col_base + (panel_width - 1 - panel_x) * source_width;
            for (int panel_y = 0; panel_y < panel_rows; ++panel_y) {
                target[panel_y * panel_width + panel_x] = source_row[panel_y];
            }
        }
    } else {
        const int panel_width = x2 - x1;
        const int panel_rows = slice_end - slice_start;
        for (int panel_y = 0; panel_y < panel_rows; ++panel_y) {
            const auto *source_row = source + (slice_end - 1 - y1 - panel_y) * source_width;
            auto *dst_row = target + panel_y * panel_width;
            for (int panel_x = 0; panel_x < panel_width; ++panel_x) {
                dst_row[panel_x] = source_row[panel_width - 1 - panel_x];
            }
        }
    }
}

void applyTouchRotation(esp_lcd_touch_handle_t touch, uint8_t rotation)
{
    if (!touch) return;
    static constexpr struct {
        bool mirror_x;
        bool mirror_y;
        bool swap_xy;
    } tTouchMap[4] = {
        {false, true, true},   // 0°
        {false, false, false}, // 90° CW
        {true, false, true},   // 180°
        {true, true, false},   // 270° CW
    };
    const auto &cfg = tTouchMap[rotation & 3];
    esp_lcd_touch_set_mirror_x(touch, cfg.mirror_x);
    esp_lcd_touch_set_mirror_y(touch, cfg.mirror_y);
    esp_lcd_touch_set_swap_xy(touch, cfg.swap_xy);
}

// LVGL 提交刷新区域时调用，实际传输完成由 onColorTransferDone 通知。
esp_err_t drawStagedRegion(lv_display_t *, esp_lcd_panel_handle_t panel, int x1, int y1, int x2, int y2,
                          const void *pixels, void *context)
{
    // 1. 检查刷新范围和双像素对齐
    if (x1 < 0 || y1 < 0 || x2 > BSP_LCD_H_RES || y2 > BSP_LCD_V_RES ||
        x2 <= x1 || y2 <= y1 || ((x1 | y1 | x2 | y2) & 1) != 0) {
        return ESP_ERR_INVALID_ARG;
    }

    // 2. 按当前方向计算面板行宽与总行数，判断能否使用动画专用缓冲区
    auto &state = *static_cast<TransferState *>(context);
    const uint8_t rot = state.rotation;
    const bool transposed = (rot == 0 || rot == 2);
    const auto *source = static_cast<const uint16_t *>(pixels);
    const int source_width = x2 - x1;
    const int panel_width = transposed ? (y2 - y1) : (x2 - x1);
    const int total_rows = transposed ? (x2 - x1) : (y2 - y1);
    const bool use_psram = esp_ptr_external_ram(pixels);
    const auto &region = state.animation_area;
    const bool use_animation_buffer = use_psram && state.animation_buffer &&
        x1 >= region.x1 && x2 - 1 <= region.x2 && y1 >= region.y1 && y2 - 1 <= region.y2;

    // 3. 计算分片大小并预置待完成的传输数
    const int rows_per_slice = (!use_psram || use_animation_buffer) ? total_rows :
        static_cast<int>(kDmaBytes / (panel_width * kPixelBytes)) & ~1;
    const int slices = (total_rows + rows_per_slice - 1) / rows_per_slice;
    state.pending_transfers.store(slices, std::memory_order_release);

    // 4. 按方向切分并提交各分片，失败时等待在途传输结束
    constexpr int kRes = BSP_LCD_H_RES;
    int slice = 0;
    const auto submit = [&](int s_start, int s_end, int px1, int py1, int px2, int py2) {
        auto *staging = use_animation_buffer ? state.animation_buffer : state.staging[use_psram ? (slice & 1) : 1];
        copyRotatedSlice(static_cast<uint16_t *>(staging), source, source_width,
                         rot, x1, y1, x2, y2, s_start, s_end);
        ++slice;
        return writePanelRegion(panel, px1, py1, px2, py2, staging);
    };

    esp_err_t result = ESP_OK;
    if (rot == 0) {
        for (int right = x2; right > x1 && result == ESP_OK; ) {
            const int left = std::max(right - rows_per_slice, x1);
            result = submit(left, right, y1, kRes - right, y2, kRes - left);
            right = left;
        }
    } else if (rot == 1) {
        for (int top = y1; top < y2 && result == ESP_OK; ) {
            const int bottom = std::min(top + rows_per_slice, y2);
            result = submit(top, bottom, x1, top, x2, bottom);
            top = bottom;
        }
    } else if (rot == 2) {
        for (int left = x1; left < x2 && result == ESP_OK; ) {
            const int right = std::min(left + rows_per_slice, x2);
            result = submit(left, right, kRes - y2, left, kRes - y1, right);
            left = right;
        }
    } else {
        for (int bottom = y2; bottom > y1 && result == ESP_OK; ) {
            const int top = std::max(bottom - rows_per_slice, y1);
            result = submit(top, bottom, kRes - x2, kRes - bottom, kRes - x1, kRes - top);
            bottom = top;
        }
    }
    if (result != ESP_OK) {
        waitForQueuedPanelTransfers(state.io);
        state.pending_transfers.store(0, std::memory_order_release);
    }
    return result;
}

}

namespace {
esp_err_t writeDisplayBrightness(uint8_t percent)
{
    // 将亮度百分比映射到面板寄存器 0x51 的 0～255 级。
    constexpr int kQspiWriteBrightness = 0x02 << 24 | 0x51 << 8;
    const uint8_t level = std::min<uint8_t>(percent, 100) * 255 / 100;
    return transfer.io ? esp_lcd_panel_io_tx_param(transfer.io, kQspiWriteBrightness, &level, 1)
                       : ESP_ERR_INVALID_STATE;
}
}

bool setDisplayBrightness(uint8_t percent)
{
    if (writeDisplayBrightness(percent) != ESP_OK) {
        TL_LOGW("Unable to set panel brightness to %u%%", unsigned(percent));
        return false;
    }
    return true;
}

esp_err_t setDisplayPower(bool on)
{
    // 1. 检查面板和通信句柄
    ESP_RETURN_ON_FALSE(transfer.panel && transfer.io, ESP_ERR_INVALID_STATE, tTag, "missing panel");

    // 2. 开屏时先退出休眠，再开启显示
    if (on) {
        ESP_RETURN_ON_ERROR(esp_lcd_panel_disp_sleep(transfer.panel, false), tTag, "CO5300 Sleep Out");
        return esp_lcd_panel_disp_on_off(transfer.panel, true);
    }

    // 3. 关屏时等待传输结束，亮度归零后关闭显示并休眠
    ESP_RETURN_ON_ERROR(waitForQueuedPanelTransfers(transfer.io), tTag, "pending pixel transfers");
    ESP_RETURN_ON_ERROR(writeDisplayBrightness(0), tTag, "CO5300 brightness");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_disp_on_off(transfer.panel, false), tTag, "CO5300 display off");
    return esp_lcd_panel_disp_sleep(transfer.panel, true);
}

void setDisplayAnimationRegion(const lv_area_t *area)
{
    // 1. 停用旧区域，等待传输结束后释放缓冲区
    if (transfer.animation_buffer) {
        transfer.animation_area = {0, 0, -1, -1};
        const auto result = waitForQueuedPanelTransfers(transfer.io);
        if (result != ESP_OK) {
            TL_LOGW("Unable to release animation DMA buffer: %s", esp_err_to_name(result));
            return;
        }
        heap_caps_free(transfer.animation_buffer);
        transfer.animation_buffer = nullptr;
    }

    // 2. 仅为使用 PSRAM 绘图的新区域分配缓冲区
    if (!area || !transfer.display || !esp_ptr_external_ram(lv_display_get_buf_active(transfer.display)->data)) {
        return;
    }

    // 3. 对齐区域边界，检查所需字节数
    lv_area_t region = *area;
    alignPanelArea(&region, nullptr);
    const auto bytes = static_cast<size_t>(lv_area_get_size(&region)) * kPixelBytes;
    if (bytes == 0 || bytes > kAnimationDmaBytes) {
        return;
    }

    // 4. 申请内部 DMA 缓冲区，成功后记录新区域
    transfer.animation_buffer = heap_caps_aligned_alloc(kDmaAlignment, bytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA);
    if (!transfer.animation_buffer) {
        TL_LOGW("Unable to reserve %zu bytes for contiguous animation transfers", bytes);
        return;
    }
    transfer.animation_area = region;
}

lv_display_t *startDisplay(lv_indev_t *&touch_input)
{
    // 1. 初始化 LVGL 适配器，设置任务栈为 12 KiB
    esp_lv_adapter_config_t adapter = ESP_LV_ADAPTER_DEFAULT_CONFIG();
    adapter.task_stack_size = 12 * 1024;
    if (esp_lv_adapter_init(&adapter) != ESP_OK) {
        return nullptr;
    }

    // 2. 创建面板，关闭适配器默认的显示回调注册
    esp_lcd_panel_handle_t panel = nullptr;
    esp_lcd_panel_io_handle_t io = nullptr;
    if (createPanel(panel, io) != ESP_OK) {
        return nullptr;
    }
    if (esp_lv_adapter_set_default_display_idf_callback_registration_enabled(false) != ESP_OK) {
        return nullptr;
    }

    // 3. 注册显示设备，检查内部 DMA 缓冲区并设置区域对齐规则
    esp_lv_adapter_display_config_t profile = ESP_LV_ADAPTER_DISPLAY_SPI_WITHOUT_PSRAM_DEFAULT_CONFIG(
        panel, io, BSP_LCD_H_RES, BSP_LCD_V_RES, ESP_LV_ADAPTER_ROTATE_0);
    profile.profile.buffer_height = kDrawLines;
    profile.profile.require_double_buffer = false;
    auto *display = esp_lv_adapter_register_display(&profile);
    auto *buffer = display ? lv_display_get_buf_active(display) : nullptr;
    if (!buffer || buffer->data_size < kDmaBytes || !esp_ptr_dma_capable(buffer->data)) {
        TL_LOGE("Unable to allocate the internal DMA buffer");
        return nullptr;
    }
    if (esp_lv_adapter_set_area_rounder_cb(display, alignPanelArea, nullptr) != ESP_OK) {
        return nullptr;
    }

    // 4. 保存传输状态，注册分片绘制和传输完成回调
    transfer.io = io;
    transfer.panel = panel;
    transfer.display = display;
    transfer.dma_buffer = buffer;
    const esp_lcd_panel_io_callbacks_t io_callbacks{.on_color_trans_done = onColorTransferDone};
    const esp_lv_adapter_draw_bitmap_callbacks_t draw_callbacks{.custom_draw_bitmap = drawStagedRegion};
    if (esp_lcd_panel_io_register_event_callbacks(io, &io_callbacks, &transfer) != ESP_OK ||
        esp_lv_adapter_set_draw_bitmap_callbacks(display, &draw_callbacks, &transfer) != ESP_OK) {
        return nullptr;
    }

    // 5. 准备 DMA 中转区，尝试启用 PSRAM 双缓冲整帧绘图
    transfer.staging[0] = buffer->data;
    transfer.staging[1] = heap_caps_aligned_alloc(kDmaAlignment, kDmaBytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA);
    const int psram_count = transfer.staging[1] ? installPsramBuffers(display) : 0;
    // 第二块内存申请失败时，将原缓冲区拆分为绘图区和中转区。
    if (!transfer.staging[1]) {
        buffer->data_size = kFallbackDrawBytes;
        transfer.staging[1] = buffer->data + kFallbackDrawBytes;
    }

    // 6. 交换触摸坐标轴并镜像 Y 轴，创建触摸设备并保存句柄供四向旋转复用
    bsp_display_cfg_t touch_config{};
    touch_config.touch_flags.swap_xy = true;
    touch_config.touch_flags.mirror_y = true;
    esp_lcd_touch_handle_t touch = nullptr;
    if (bsp_touch_new(&touch_config, &touch) != ESP_OK) {
        return nullptr;
    }
    transfer.touch = touch;
    applyTouchRotation(touch, transfer.rotation);

    // 7. 绑定触摸输入并启动 LVGL 任务
    const esp_lv_adapter_touch_config_t input = ESP_LV_ADAPTER_TOUCH_DEFAULT_CONFIG(display, touch);
    touch_input = esp_lv_adapter_register_touch(&input);
    if (!touch_input || esp_lv_adapter_start() != ESP_OK) {
        return nullptr;
    }

    // 8. 记录实际缓冲方案并返回显示句柄
    if (psram_count > 0) {
        TL_LOGI("AMOLED ready at %d MHz QSPI with %d x %zu-byte PSRAM draw buffers and two SRAM staging buffers (%d lines)",
                 kPanelClockHz / 1000000, psram_count, kFrameBytes, kDrawLines);
    } else {
        TL_LOGW("PSRAM draw buffer unavailable; AMOLED ready with an internal draw buffer and staging");
    }
    return display;
}

bool setDisplayRotation(uint8_t rotation)
{
    const uint8_t next = rotation & 3;
    if (!transfer.io || !transfer.display || !transfer.touch) {
        return false;
    }
    if (transfer.rotation == next) {
        return true;
    }
    // 1. 排空在途 DMA 传输，防止旋转切换时读写竞争
    if (waitForQueuedPanelTransfers(transfer.io) != ESP_OK) {
        TL_LOGW("Wait panel transfers before rotate failed");
        return false;
    }

    // 2. 同步切换显示与触摸方向，并标记当前屏整屏重绘
    transfer.rotation = next;
    applyTouchRotation(transfer.touch, next);
    if (auto *screen = lv_display_get_screen_active(transfer.display)) {
        lv_obj_invalidate(screen);
    }
    TL_LOGI("Display rotation=%u (%u deg)", unsigned(next), unsigned(next) * 90);
    return true;
}

uint8_t displayRotation()
{
    return transfer.rotation;
}

}
