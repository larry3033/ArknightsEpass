/*
 * 电池状态图标（canvas 自绘电池 + "充电中"文字）
 *
 * 3.7~4.2V：绿色填充按电量增减；>4.3V：显示"充电中" + 填充脉冲动画。
 */
#pragma once

#include "lvgl.h"

void battery_widget_create(lv_obj_t *parent, const lv_font_t *font);
