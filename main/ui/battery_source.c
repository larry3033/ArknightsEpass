/*
 * battery_source.c - 电池电压 ADC 读取（实机版）
 *
 * IO4 = ADC1_CH3，2×68K 分压（Vadc = Vbat/2）。
 * 与 adc_keys 共用 ADC1 单元，通过导出句柄访问。
 */
#include "battery_source.h"
#include "input/adc_keys.h"
#include "esp_log.h"
#include "esp_adc/adc_oneshot.h"

static const char *TAG = "batt_src";

#define BATT_ADC_CHANNEL ADC_CHANNEL_3   /* IO4 = ADC1_CH3 */

static adc_oneshot_unit_handle_t s_adc_unit = NULL;
static adc_channel_t s_adc_chan = BATT_ADC_CHANNEL;
static bool s_init = false;

esp_err_t battery_source_init(void)
{
    s_adc_unit = adc_keys_get_unit();
    if (!s_adc_unit) {
        ESP_LOGE(TAG, "ADC unit not ready (call after adc_keys_init)");
        return ESP_ERR_INVALID_STATE;
    }

    adc_oneshot_chan_cfg_t chan_cfg = {
        .atten = ADC_ATTEN_DB_12,
        .bitwidth = ADC_BITWIDTH_12,
    };
    esp_err_t ret = adc_oneshot_config_channel(s_adc_unit, s_adc_chan, &chan_cfg);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "config channel failed: %s", esp_err_to_name(ret));
        return ret;
    }

    s_init = true;
    ESP_LOGI(TAG, "battery ADC ready (GPIO 4, chan %d)", (int)s_adc_chan);
    return ESP_OK;
}

int battery_source_get_voltage_mv(void)
{
    if (!s_init || !s_adc_unit) return 0;

    int raw = 0;
    esp_err_t err = adc_oneshot_read(s_adc_unit, s_adc_chan, &raw);
    if (err != ESP_OK) return 0;

    /* 12bit ADC, 12dB atten (0~3.3V), 2×68K 分压 → Vbat = Vadc * 2 */
    int mv = raw * 3300 / 4095 * 2;
    return mv;
}
