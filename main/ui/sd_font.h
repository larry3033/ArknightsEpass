/*
 * sd_font.h - SD 卡全字库回退加载器
 */
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

/* 尝试从 SD 卡加载全字库并挂到 LVGL fallback 链。
 * 需先挂载 SD 卡（anim_source_init 之后调用）。
 * SD 卡不在 / 文件缺失时静默跳过。
 *
 * 字体文件路径：
 *   /sd/fonts/gb2312_16.bin  (lv_font_conv --format bin --size 16 ...)
 *   /sd/fonts/gb2312_24.bin
 */
void sd_font_init(void);

#ifdef __cplusplus
}
#endif
