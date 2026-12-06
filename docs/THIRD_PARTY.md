# 来源与第三方组件

本工程平台接口派生自 Desk Buddy，Copyright 2026 Wulu，Apache-2.0，见 [LICENSE](../LICENSE)。修改文件已注明来源及修改日期；新增接口按本工程硬件范围提取，未复制原桌面、应用及素材。逐文件来源与源 SHA-256 见 [来源记录](source-provenance.json)。

第三方组件从源工程 managed_components 按依赖闭包复制到本工程 components，保留完整组件快照与原许可证、版权、组件清单、CHECKSUMS.json，不修改第三方实现。各组件的许可证以其目录内 LICENSE、license.txt 或对应随附文件为准。

ESP-IDF 未复制，使用已有 ESP-IDF 6.1.0 环境。LVGL 为 MIT；乐鑫/微雪 BSP 与驱动见各自 Apache-2.0 许可证；FreeType、PNG、JPEG、zlib 等传递依赖的许可证也随组件保留。

| 本地组件 | 固定快照版本 |
| --- | --- |
| `espressif/button` | 4.2.3 |
| `espressif/cmake_utilities` | 0.5.3 |
| `espressif/esp_codec_dev` | 1.5.11 |
| `espressif/esp_io_expander` | 1.2.1 |
| `espressif/esp_lcd_co5300` | 2.2.0 |
| `espressif/esp_lcd_panel_io_additions` | 1.0.1~1 |
| `espressif/esp_lcd_touch` | 1.2.1 |
| `espressif/esp_lv_decoder` | 0.5.1 |
| `espressif/esp_lv_fs` | 1.0.1 |
| `espressif/esp_lvgl_adapter` | 0.6.4 |
| `espressif/esp_mmap_assets` | 2.0.1 |
| `espressif/esp_new_jpeg` | 1.0.2 |
| `espressif/freetype` | 2.15.0 |
| `espressif/knob` | 1.1.0 |
| `espressif/libpng` | 1.6.59~1 |
| `espressif/qoi` | 0.20260529.0 |
| `espressif/usb` | 1.5.0 |
| `espressif/zlib` | 1.4.0 |
| `lvgl/lvgl` | 9.4.0 |
| `waveshare/esp32_s3_touch_amoled_2_16` | 2.0.1 |
| `waveshare/esp_lcd_touch_cst9217` | 2.0.0 |
| `waveshare/qmi8658` | 2.0.2 |

这些版本由本地快照固定；组件清单仍保留上游的版本范围。后续 IDF 依赖解析需要确认本地组件覆盖关系；本轮没有解析依赖或生成新的锁文件。适配器引入图像解码、字体、文件系统等传递依赖，保留它们不表示本项目已经启用对应业务。
