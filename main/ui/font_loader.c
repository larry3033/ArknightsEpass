/*
 * font_loader.c - 从 Flash 分区 MMAP 加载全 GB2312 字库（零 RAM 拷贝）
 *
 * 注意：当前运行时未接入本模块。实际字体方案是「固件内嵌子集字库（cn16/cn24）
 * + SD 卡 TTF 全字库回退（sd_font.c）」，已覆盖全部 UI 文字。
 * 本模块保留为「分区全字库」方案的备用实现（不占 RAM，但需要预烧写 fonts 分区）。
 *
 * 分区 "fonts" 布局（8MB raw data）：
 *   offset 0x000000: gb2312_16.bin (2,322,756 bytes)
 *   offset 0x280000: gb2312_24.bin (4,280,584 bytes)
 *
 * 用 esp_partition_mmap 将 .bin 文件映射到 D-MMU 地址空间，
 * lv_binfont_create_from_buffer 通过 MEMFS 直接引用 MMAP 指针，
 * 字形数据由 MMU 按需从 Flash 读取，不占用 RAM。
 *
 * 同步：font_loader_init() 创建信号量 → 加载完成后 give；
 *       font_loader_wait_ready() 阻塞等待该信号量，支持多核并行启动。
 */
#include "font_loader.h"

#include "esp_log.h"
#include "esp_partition.h"
#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

/* 访问 lv_font_fmt_txt_dsc_t.bitmap_format 修正 lv_font_conv 的
 * compression_id=6 → 2-bit 截断问题（见 create_font_from_mmap） */
#include "font/fmt_txt/lv_font_fmt_txt.h"

#define TAG "font_loader"

/* 分区内偏移 */
#define FONT16_OFFSET  0x000000
#define FONT24_OFFSET  0x280000

/* MMAP 句柄 */
static const void             *s_fonts_ptr = NULL;
static esp_partition_mmap_handle_t s_mmap_handle = 0;

static lv_font_t *s_font16 = NULL;
static lv_font_t *s_font24 = NULL;

/* 同步：font_loader_init 创建 + give；font_loader_wait_ready take */
static SemaphoreHandle_t s_fonts_ready_sem = NULL;

static lv_font_t *create_font_from_mmap(const void *base, uint32_t offset, uint32_t max_size)
{
    lv_font_t *font = lv_binfont_create_from_buffer(
        (void *)((const uint8_t *)base + offset), max_size);

    if (font) {
        /* lv_font_conv 生成的 binfont 头部 compression_id=6，但 LVGL
         * lv_binfont_loader 将其存入 2-bit bitmap_format 字段时高位截断，
         * 6 (0b110) → 2 (0b10 = LV_FONT_FMT_TXT_COMPRESSED_NO_PREFILTER)。
         * 无论截断结果如何，bpp=4 抗锯齿字体的 prefilter 必须打开，
         * 否则字形边缘发糊。直接设为 LV_FONT_FMT_TXT_COMPRESSED (1)。 */
        lv_font_fmt_txt_dsc_t *fdsc = (lv_font_fmt_txt_dsc_t *)font->dsc;
        int old_fmt = fdsc->bitmap_format;
        fdsc->bitmap_format = 1;   /* LV_FONT_FMT_TXT_COMPRESSED */
        ESP_LOGI(TAG, "bitmap_format %d→1 (enable prefilter for sharp AA)", old_fmt);
    }

    return font;
}

void font_loader_init(void)
{
    /* 最先创建信号量——主线程可能比本任务先走到 wait */
    s_fonts_ready_sem = xSemaphoreCreateBinary();

    const esp_partition_t *part = esp_partition_find_first(
        ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, "fonts");
    if (!part) {
        ESP_LOGW(TAG, "no 'fonts' partition found — check partitions.csv & run flash_fonts.ps1");
        xSemaphoreGive(s_fonts_ready_sem);
        return;
    }

    ESP_LOGI(TAG, "fonts partition at 0x%lx, size 0x%lx",
             (unsigned long)part->address, (unsigned long)part->size);

    /* MMAP 整个分区：数据按 MMU 按需读取，不占 RAM */
    esp_err_t err = esp_partition_mmap(part, 0, part->size,
                                       ESP_PARTITION_MMAP_DATA,
                                       &s_fonts_ptr, &s_mmap_handle);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "mmap failed: %s", esp_err_to_name(err));
        xSemaphoreGive(s_fonts_ready_sem);
        return;
    }

    /* 16px @ offset 0 */
    s_font16 = create_font_from_mmap(s_fonts_ptr, FONT16_OFFSET,
                                     part->size - FONT16_OFFSET);
    if (s_font16) {
        ESP_LOGI(TAG, "16px font loaded, line_height=%d", s_font16->line_height);
    } else {
        ESP_LOGW(TAG, "16px font parse failed — fonts partition may be empty/unflashed. Run flash_fonts.ps1");
    }

    /* 24px @ offset 0x280000 */
    s_font24 = create_font_from_mmap(s_fonts_ptr, FONT24_OFFSET,
                                     part->size - FONT24_OFFSET);
    if (s_font24) {
        ESP_LOGI(TAG, "24px font loaded, line_height=%d", s_font24->line_height);
    } else {
        ESP_LOGW(TAG, "24px font parse failed — fonts partition may be empty/unflashed. Run flash_fonts.ps1");
    }

    /* 通知等待者：字库加载完成（无论成功失败） */
    xSemaphoreGive(s_fonts_ready_sem);
}

void font_loader_wait_ready(void)
{
    /* 极少数情况：主线程比 font_loader 任务先到，自旋等信号量创建 */
    if (!s_fonts_ready_sem) {
        while (!s_fonts_ready_sem) {
            vTaskDelay(pdMS_TO_TICKS(5));
        }
    }
    xSemaphoreTake(s_fonts_ready_sem, portMAX_DELAY);
}

const lv_font_t *font_loader_get_16(void)
{
    return s_font16;
}

const lv_font_t *font_loader_get_24(void)
{
    return s_font24;
}
