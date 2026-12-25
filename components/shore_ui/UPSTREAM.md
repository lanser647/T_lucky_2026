# ShoreUI · T_lucky 480×480 方屏移植

[上游](https://github.com/terry65536/ShoreUI/tree/3282db49ce88cf06d5cd5d5e987f66c44a72fb80) 0.31.0，commit 3282db49ce88cf06d5cd5d5e987f66c44a72fb80。保留根 LICENSE（MIT，Copyright 2026 ShoreUI contributors），字体另见 licenses/ 的两份 SIL OFL 1.1。未复制 LVGL、Montserrat、板级示例、其他应用、TraceKit 或模拟器。

- 核心：原样保留 coast.c、model.c、paint.c、palette.c 和 shore_timewheel.h 的逻辑，统一 LF。裁剪 shore_palette.h、shore_targets.h、internal.h 中未引入应用的依赖和声明。internal.h 将 9.6 的 flag/state 便捷函数映射到 9.4 公开接口。本地 CMake 依赖工程的 lvgl__lvgl 和 heap，不使用上游强制 9.6.0~1 的 manifest。
- shore_ui.h/c：增加外部分钟跟随、无效时间占位和独立渲染暂停。首次时间操作发 VALUE_CHANGED，外观改变也发此事件；READY 向宿主请求现在。仅目标 480 方屏验证了新增的主题和回到现在热区。海湾索引 0/1/2 对应潭影湾、闻风港、静月岛。补充回调注册、纹理创建失败回收；timeline.c、timewheel.c 同样检查注册失败。
- scene.c：ESP 端仅从可按字节访问的 PSRAM 分配，保留至少 62400 B 复用两种布局，代替失败后继续降采样；创建失败由宿主保留原页。9.4 局部更新按运动包围盒的纵向范围扩展到场景全宽，避免软件缩放在不同裁剪宽度下的取样偏差。不是全屏逐帧刷新。
- src/fonts/shore_f*.c：基于上游 tools/fonts.py 重新生成。下载 Google Fonts ofl/notosanssc/NotoSansSC[wght].ttf 和 ofl/spacegrotesk/SpaceGrotesk[wght].ttf，分别重命名为 notosanssc.ttf 和 spacegrotesk.ttf。SHA256 分别为 a3041811a78c361b1de50f953c805e0244951c21c5bd412f7232ef0d899af0da 和 acad6de1fc93436f5c0f1f4137751ef04f1aea3063e7036535970ffcfbd79f72。使用 fontTools、lv_font_conv 1.5.3，原字重 550/600 和 4 bpp。将 cn 的前三个地名替换为“潭影湾闻风港静月岛回到现在主题”，wizard 置空，digits 末尾追加 ASCII 连字符。保留 14 档字号，日常构建无需字体工具。
- 更新时以该 SHA 做三方比较，先对照以上差异再替换。重点复查 9.4 缩放局刷与整帧像素对照、对象释放、三个地名、滚轮提交与取消、隐藏控件和系统暂停。移植仅使用当前 LVGL 任务，不从硬件任务调用控件。
