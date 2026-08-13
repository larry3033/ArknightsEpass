/*
 * 电池电压数据源（毫伏）
 *
 * 实机：IO4（ADC1_CH3），2×68K 分压 → ADC = Vbat/2，读取后 ×2。
 * 阈值约定：3.7~4.2V 正常；>4.3V = 充电（BMS 直通 USB 供电）。
 */
#pragma once

#include "esp_err.h"

/**
 * @brief 初始化电池 ADC 通道（需在 adc_keys_init 之后调用，共用 ADC1 单元）
 */
esp_err_t battery_source_init(void);

/**
 * @brief 获取当前电池电压（毫伏）。未初始化时返回 0。
 */
int battery_source_get_voltage_mv(void);
