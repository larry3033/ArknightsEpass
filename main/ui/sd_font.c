/*
 * sd_font.c - SD 卡字体回退（Tiny TTF 按需渲染）
 *
 * 使用 LVGL Tiny TTF 渲染器从 SD 卡上的 TrueType 字体文件按需渲染 CJK 字形。
 * 字形数据缓存在 PSRAM（默认每种尺寸 128 个字形），总 PSRAM < 100KB。
 *
 * SD 卡字体文件（放 /fonts/ 目录下）：
 *   /fonts/simhei.ttf    CJK TrueType 字体（或其他支持中文的 TTF）
 *
 * LVGL POSIX FS 驱动将 P:/sd/... 映射到 VFS /sd/...，无需 SD 卡卸载。
 */
#include "sd_font.h"

#include "esp_log.h"
#include "lvgl.h"
#include "esp_lvgl_port.h"
#include "sd_card.h"

#define TAG "sd_font"

/* LVGL POSIX FS 驱动字母 = 'P'（见 sdkconfig CONFIG_LV_FS_POSIX_LETTER=80） */
#define TTF_PATH        "P:/sd/fonts/simhei.ttf"
#define CACHE_GLYPH_CNT 128

/* app.c 暴露的可变字体包装 */
extern lv_font_t s_font_small;
extern lv_font_t s_font_big;

static lv_font_t *s_ttf16 = NULL;
static lv_font_t *s_ttf24 = NULL;
static bool       s_attempted = false;

void sd_font_init(void)
{
    if (s_attempted) return;
    s_attempted = true;

    if (!sd_card_is_mounted()) {
        ESP_LOGW(TAG, "SD not mounted, skip TTF fallback");
        return;
    }

    /* 16px TTF 回退字体 */
    s_ttf16 = lv_tiny_ttf_create_file_ex(TTF_PATH, 16,
                                         LV_FONT_KERNING_NORMAL,
                                         CACHE_GLYPH_CNT);
    if (!s_ttf16) {
        ESP_LOGW(TAG, "TTF 16px create failed: %s", TTF_PATH);
    } else {
        ESP_LOGI(TAG, "TTF 16px created, line_height=%d, cache=%d glyphs",
                 s_ttf16->line_height, CACHE_GLYPH_CNT);
    }

    /* 24px TTF 回退字体 */
    s_ttf24 = lv_tiny_ttf_create_file_ex(TTF_PATH, 24,
                                         LV_FONT_KERNING_NORMAL,
                                         CACHE_GLYPH_CNT);
    if (!s_ttf24) {
        ESP_LOGW(TAG, "TTF 24px create failed: %s", TTF_PATH);
    } else {
        ESP_LOGI(TAG, "TTF 24px created, line_height=%d, cache=%d glyphs",
                 s_ttf24->line_height, CACHE_GLYPH_CNT);
    }

    if (!s_ttf16 && !s_ttf24) {
        ESP_LOGW(TAG, "no TTF fonts available — UI limited to built-in subset");
        return;
    }

    /* 挂 fallback 链 */
    lvgl_port_lock(0);
    if (s_ttf16) {
        s_font_small.fallback = s_ttf16;
        ESP_LOGI(TAG, "fallback: 16px subset -> SD TTF");
    }
    if (s_ttf24) {
        s_font_big.fallback = s_ttf24;
        ESP_LOGI(TAG, "fallback: 24px subset -> SD TTF");
    }
    lvgl_port_unlock();
}
