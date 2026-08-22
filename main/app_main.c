/*
 * 电子通行证 - 应用入口
 *
 * 初始化 NV3007 142x428 SPI 屏，接入 LVGL v9，启动 UI 骨架：
 * 开机即播放器（MJPEG 入场动画 1 次 → 循环动画），返回键呼出菜单。
 * 字体：固件内嵌子集字库（cn16/cn24），SD 卡全字库作为回退。
 */
#include <assert.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_err.h"
#include "esp_lvgl_port.h"
#include "lvgl.h"
#include "nvs_flash.h"
#include "esp_netif.h"
#include "esp_event.h"
#include "display/nv3007.h"
#include "input/adc_keys.h"
#include "ui/app.h"
#include "ui/sd_card.h"
#include "ui/settings_store.h"
#include "wifi/wifi_discovery.h"
#include "wifi/bump_transfer.h"
#include "wifi/phone_sync.h"
#include <stdio.h>
#include <string.h>
#include "cJSON.h"
#include "esp_heap_caps.h"

static const char *TAG = "epass";

void app_main(void)
{
    // 1. 挂载 SD 卡（保持挂载，供 Tiny TTF / 动画 / MJPEG 共用）
    ESP_LOGI(TAG, "mounting SD card...");
    esp_err_t sd_ret = sd_card_mount();
    if (sd_ret != ESP_OK) {
        ESP_LOGW(TAG, "SD not available: %s — running without SD features",
                 esp_err_to_name(sd_ret));
    }

    // 1.5. 初始化 NVS + netif + event loop（WiFi 前置）
    ESP_LOGI(TAG, "init NVS...");
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);

    ESP_LOGI(TAG, "init settings store...");
    settings_store_init();

    ESP_LOGI(TAG, "init netif + event loop...");
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());

    // 1.6. WiFi 发现模块初始化（仅配置不启动射频；射频电源由下方 rf_enabled 决定）
    ESP_LOGI(TAG, "init WiFi discovery...");
    char dev_name[32] = "epass01";
    /* 设备名优先读 /sd/meta.json 的 "name" 字段（上位机写入），无则用默认。
     * 注意：main task 栈仅 3584B，JSON 缓冲区必须走堆，不能放栈上。 */
    FILE *meta_f = fopen("/sd/meta.json", "rb");
    if (meta_f) {
        char *buf = heap_caps_malloc(1024, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (buf) {
            size_t n = fread(buf, 1, 1023, meta_f);
            buf[n] = '\0';
            cJSON *root = cJSON_Parse(buf);
            cJSON *name = root ? cJSON_GetObjectItem(root, "name") : NULL;
            if (name && cJSON_IsString(name) && name->valuestring && name->valuestring[0]) {
                strncpy(dev_name, name->valuestring, sizeof(dev_name) - 1);
                dev_name[sizeof(dev_name) - 1] = '\0';
                ESP_LOGI(TAG, "device name from meta.json: \"%s\"", dev_name);
            }
            if (root) cJSON_Delete(root);
            free(buf);
        } else {
            ESP_LOGW(TAG, "meta.json buf alloc failed");
        }
        fclose(meta_f);
    } else {
        ESP_LOGI(TAG, "no /sd/meta.json, default name \"%s\"", dev_name);
    }
    ret = wifi_discovery_init(dev_name);
    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "WiFi discovery init failed: %s — continuing without WiFi",
                 esp_err_to_name(ret));
    } else {
        /* 应用无线射频开关（NVS 持久化，默认开）。关闭时射频完全下电省电。 */
        wifi_discovery_set_radio_enabled(settings_load_rf_enabled(true));
    }

    // 1.7. 碰一碰传输模块初始化（worker 任务 + STA 事件）
    ESP_LOGI(TAG, "init bump transfer...");
    bump_transfer_init();

    // 1.8. 手机同步模块初始化（读取 meta bio 缓存；HTTP server 按需启动）
    ESP_LOGI(TAG, "init phone sync...");
    phone_sync_init();

    // 2. 初始化 NV3007 显示屏
    esp_lcd_panel_handle_t panel = nv3007_init();
    esp_lcd_panel_io_handle_t io = nv3007_get_io();

    // 3. 初始化 LVGL
    const lvgl_port_cfg_t lvgl_cfg = ESP_LVGL_PORT_INIT_CONFIG();
    ESP_ERROR_CHECK(lvgl_port_init(&lvgl_cfg));

    // 4. 添加显示
    const lvgl_port_display_cfg_t disp_cfg = {
        .io_handle = io,
        .panel_handle = panel,
        .control_handle = panel,
        .buffer_size = NV3007_H_RES * NV3007_BUFFER_LINES,
        .double_buffer = true,
        .hres = NV3007_H_RES,
        .vres = NV3007_V_RES,
        .color_format = LV_COLOR_FORMAT_RGB565,
        .rotation = { .swap_xy = false, .mirror_x = true, .mirror_y = true },
        .flags = {
            .buff_dma = 1,
            .buff_spiram = 1,   /* 全屏双缓冲走 PSRAM，省内部 DRAM 给 WiFi */
            .swap_bytes = 1,
        },
    };
    lv_display_t *disp = lvgl_port_add_disp(&disp_cfg);
    assert(disp != NULL);
    /* 提高显示刷新上限（默认 30ms → 20ms，即 50Hz 上限），
     * 配合 mjpeg 解码/呈现解耦支持更高播放帧率 */
    lv_timer_set_period(lv_display_get_refr_timer(disp), 20);
    ESP_LOGI(TAG, "display added");

    // 5. ADC 按键
    ESP_LOGI(TAG, "init adc keys...");
    ESP_ERROR_CHECK(adc_keys_init());
    ESP_LOGI(TAG, "adc keys done");

    // 6. 应用骨架
    app_init(disp);

    ESP_LOGI(TAG, "epass app ready (%dx%d)", NV3007_H_RES, NV3007_V_RES);
}
