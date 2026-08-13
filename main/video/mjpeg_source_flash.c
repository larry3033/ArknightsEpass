/*
 * 内嵌 flash MJPEG 数据源
 *
 * 通过 EMBED_FILES 嵌入固件两段动画：
 *   - intro.mjpeg  → 入场动画（只播 1 次）
 *   - loop.mjpeg   → 循环动画（无限循环）
 *
 * XIP 直接读取（零拷贝）。支持多实例：每次 init 分配独立 ctx。
 */
#include "mjpeg_source.h"

#include <stdlib.h>
#include <string.h>
#include "esp_log.h"

static const char *TAG = "mjpeg_flash";

/* EMBED_FILES 生成的符号 */
extern const uint8_t intro_mjpeg_start[] asm("_binary_intro_mjpeg_start");
extern const uint8_t intro_mjpeg_end[]   asm("_binary_intro_mjpeg_end");
extern const uint8_t loop_mjpeg_start[]  asm("_binary_loop_mjpeg_start");
extern const uint8_t loop_mjpeg_end[]    asm("_binary_loop_mjpeg_end");

typedef struct {
    const uint8_t *base;   /*!< 容器起始 */
    uint32_t size;         /*!< 容器总字节数 */
    uint32_t frame_count;  /*!< 总帧数 */
    uint32_t frame_index;  /*!< 当前帧序号 */
    uint32_t cursor;       /*!< 当前帧数据在容器中的偏移 */
} flash_ctx_t;

static esp_err_t flash_open_common(mjpeg_source_t *src,
                                   const uint8_t *start, const uint8_t *end)
{
    flash_ctx_t *c = src->ctx;
    c->base = start;
    c->size = (uint32_t)(end - start);
    if (c->size < 4) {
        ESP_LOGE(TAG, "embedded mjpeg too small (%u)", c->size);
        return ESP_ERR_INVALID_SIZE;
    }
    memcpy(&c->frame_count, c->base, 4);
    c->frame_index = 0;
    c->cursor = 4;
    ESP_LOGI(TAG, "flash source: %u frames, %u bytes", c->frame_count, c->size);
    return ESP_OK;
}

static esp_err_t flash_open(mjpeg_source_t *src)
{
    return flash_open_common(src, loop_mjpeg_start, loop_mjpeg_end);
}

static esp_err_t flash_open_intro(mjpeg_source_t *src)
{
    return flash_open_common(src, intro_mjpeg_start, intro_mjpeg_end);
}

static esp_err_t flash_read_frame(mjpeg_source_t *src, const uint8_t **data, uint32_t *len)
{
    flash_ctx_t *c = src->ctx;
    if (c->frame_index >= c->frame_count || c->cursor + 4 > c->size) {
        return ESP_ERR_NOT_FOUND;
    }
    uint32_t flen;
    memcpy(&flen, c->base + c->cursor, 4);
    c->cursor += 4;
    if (c->cursor + flen > c->size) {
        return ESP_ERR_INVALID_SIZE;
    }
    *data = c->base + c->cursor;
    *len = flen;
    c->cursor += flen;
    c->frame_index++;
    return ESP_OK;
}

static bool flash_has_next(mjpeg_source_t *src)
{
    flash_ctx_t *c = src->ctx;
    return c->frame_index < c->frame_count;
}

static esp_err_t flash_rewind(mjpeg_source_t *src)
{
    flash_ctx_t *c = src->ctx;
    c->frame_index = 0;
    c->cursor = 4;
    return ESP_OK;
}

static esp_err_t flash_close(mjpeg_source_t *src)
{
    flash_ctx_t *c = src->ctx;
    if (c) {
        free(c);
        src->ctx = NULL;
    }
    return ESP_OK;
}

static esp_err_t flash_init_common(mjpeg_source_t *src, const char *name,
                                   esp_err_t (*open_fn)(mjpeg_source_t *))
{
    flash_ctx_t *c = calloc(1, sizeof(flash_ctx_t));
    if (!c) {
        return ESP_ERR_NO_MEM;
    }
    src->name = name;
    src->open = open_fn;
    src->read_frame = flash_read_frame;
    src->has_next = flash_has_next;
    src->rewind = flash_rewind;
    src->close = flash_close;
    src->ctx = c;
    return ESP_OK;
}

esp_err_t mjpeg_source_flash_init(mjpeg_source_t *src)
{
    return flash_init_common(src, "flash", flash_open);
}

esp_err_t mjpeg_source_flash_init_intro(mjpeg_source_t *src)
{
    return flash_init_common(src, "flash_intro", flash_open_intro);
}
