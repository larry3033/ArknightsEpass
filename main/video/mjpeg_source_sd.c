/*
 * SD 卡 MJPEG 数据源（SDMMC/SDIO + FATFS）
 *
 * 支持多实例：每份 init 分配独立 ctx。SD 卡由 sd_card 模块统一挂载。
 * 文件路径由调用方通过 mjpeg_source_sd_init 传入。
 */

#include "mjpeg_source.h"

#if CONFIG_EPASS_MJPEG_SOURCE_SD

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "esp_log.h"
#include "ui/sd_card.h"

static const char *TAG = "mjpeg_sd";

#define MJPEG_SD_MAX_FRAME   (64 * 1024)

typedef struct {
    FILE *fp;
    char  path[128];
    uint32_t frame_count;
    uint32_t frame_index;
    uint8_t *buf;
    uint32_t buf_cap;
} sd_ctx_t;

static esp_err_t sd_open(mjpeg_source_t *src)
{
    sd_ctx_t *c = src->ctx;
    c->buf_cap = MJPEG_SD_MAX_FRAME;
    c->buf = malloc(c->buf_cap);
    if (!c->buf) return ESP_ERR_NO_MEM;

    if (!sd_card_is_mounted()) {
        ESP_LOGE(TAG, "SD not mounted, cannot open %s", c->path);
        free(c->buf);
        c->buf = NULL;
        return ESP_ERR_NOT_FOUND;
    }

    c->fp = fopen(c->path, "rb");
    if (!c->fp) {
        ESP_LOGE(TAG, "cannot open %s", c->path);
        free(c->buf);
        c->buf = NULL;
        return ESP_ERR_NOT_FOUND;
    }

    if (fread(&c->frame_count, 4, 1, c->fp) != 1) {
        ESP_LOGE(TAG, "read frame_count failed");
        free(c->buf);
        c->buf = NULL;
        fclose(c->fp);
        c->fp = NULL;
        return ESP_FAIL;
    }
    if (c->frame_count == 0 || c->frame_count > 65535) {
        ESP_LOGE(TAG, "bad frame_count: %u (expect 1..65535)", c->frame_count);
        free(c->buf);
        c->buf = NULL;
        fclose(c->fp);
        c->fp = NULL;
        return ESP_FAIL;
    }
    c->frame_index = 0;
    ESP_LOGI(TAG, "SD source: %u frames from %s", c->frame_count, c->path);
    return ESP_OK;
}

static esp_err_t sd_read_frame(mjpeg_source_t *src, const uint8_t **data, uint32_t *len)
{
    sd_ctx_t *c = src->ctx;
    if (c->frame_index >= c->frame_count || !c->fp) return ESP_ERR_NOT_FOUND;

    /* SD 卡已拔出则立即失败，避免 fread 卡死 */
    if (!sd_card_is_mounted()) {
        ESP_LOGW(TAG, "SD removed during read");
        return ESP_ERR_NOT_FOUND;
    }

    uint32_t flen;
    if (fread(&flen, 4, 1, c->fp) != 1) return ESP_ERR_NOT_FOUND;
    if (flen > c->buf_cap) {
        ESP_LOGE(TAG, "frame too large: %u", flen);
        return ESP_ERR_INVALID_SIZE;
    }
    if (fread(c->buf, 1, flen, c->fp) != flen) return ESP_ERR_NOT_FOUND;

    *data = c->buf;
    *len  = flen;
    c->frame_index++;
    return ESP_OK;
}

static bool sd_has_next(mjpeg_source_t *src)
{
    sd_ctx_t *c = src->ctx;
    return c->frame_index < c->frame_count;
}

static esp_err_t sd_rewind(mjpeg_source_t *src)
{
    sd_ctx_t *c = src->ctx;
    if (!sd_card_is_mounted()) {
        ESP_LOGW(TAG, "SD removed, cannot rewind");
        return ESP_FAIL;
    }
    if (c->fp && fseek(c->fp, 4, SEEK_SET) == 0) {
        c->frame_index = 0;
        return ESP_OK;
    }
    return ESP_FAIL;
}

static esp_err_t sd_close(mjpeg_source_t *src)
{
    sd_ctx_t *c = src->ctx;
    /* SD 已拔出时跳过 fclose，避免卡死 */
    if (c->fp) {
        if (sd_card_is_mounted()) {
            fclose(c->fp);
        }
        c->fp = NULL;
    }
    if (c->buf) {
        free(c->buf);
        c->buf = NULL;
    }
    free(c);
    src->ctx = NULL;
    return ESP_OK;
}

esp_err_t mjpeg_source_sd_init(mjpeg_source_t *src, const char *file_path)
{
    if (!file_path || !file_path[0]) return ESP_ERR_INVALID_ARG;

    sd_ctx_t *c = calloc(1, sizeof(sd_ctx_t));
    if (!c) return ESP_ERR_NO_MEM;

    snprintf(c->path, sizeof(c->path), "%s", file_path);
    src->name = "sd";
    src->open = sd_open;
    src->read_frame = sd_read_frame;
    src->has_next = sd_has_next;
    src->rewind = sd_rewind;
    src->close = sd_close;
    src->ctx = c;
    return ESP_OK;
}

#endif /* CONFIG_EPASS_MJPEG_SOURCE_SD */
