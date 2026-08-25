/*
 * battery_widget.c - 电池状态图标（canvas 自绘电池 + "充电中"文字）
 *
 * 布局：白色电池壳 + 绿色电量填充 + 正极小头。
 * 3.4~4.1V：填充按电量增减；
 * >4.2V（充电）：左侧显示"充电中"，填充按脉冲动画上下起伏。
 * lv_timer 每 500ms 刷新一次，电压来自 battery_source。
 */
#include "battery_widget.h"
#include "battery_source.h"
#include <stdbool.h>

#define CV_W 24
#define CV_H 14
#define REFRESH_MS 500
#define CHARGE_MS  800

#define COL_OUTLINE 0xFFFFFF
#define COL_FILL    0x00C853
#define COL_NUB     0xFFFFFF
#define COL_BG      0x000000
#define COL_CHG     0xFFD600   /* 充电文字色 */

static lv_obj_t   *s_canvas       = NULL;
static lv_color_t *s_buf          = NULL;
static lv_timer_t *s_timer        = NULL;
static lv_obj_t   *s_charge_label = NULL;
static int32_t     s_pulse        = 100;
static bool        s_charging     = false;
static lv_anim_t   s_pulse_anim;

static void px(int x, int y, uint32_t c)
{
    if (x < 0 || y < 0 || x >= CV_W || y >= CV_H) return;
    lv_canvas_set_px(s_canvas, x, y, lv_color_hex(c), LV_OPA_COVER);
}

static void fill_rect(int x0, int y0, int x1, int y1, uint32_t c)
{
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++) px(x, y, c);
}

static void border_rect(int x0, int y0, int x1, int y1, uint32_t c)
{
    for (int x = x0; x <= x1; x++) { px(x, y0, c); px(x, y1, c); }
    for (int y = y0; y <= y1; y++) { px(x0, y, c); px(x1, y, c); }
}

static void battery_redraw(void);

static void pulse_cb(void *var, int32_t val)
{
    LV_UNUSED(var);
    s_pulse = val;
    battery_redraw();
}

static void battery_redraw(void)
{
    int  mv       = battery_source_get_voltage_mv();
    bool charging = mv > 4200;   /* 充电检测：满电 4.1V + 100mV 余量 */

    /* 充电状态变化：切换"充电中"文字 + 启动/停止脉冲动画 */
    if (charging != s_charging) {
        s_charging = charging;
        if (charging) {
            lv_obj_remove_flag(s_charge_label, LV_OBJ_FLAG_HIDDEN);
            lv_anim_init(&s_pulse_anim);
            lv_anim_set_var(&s_pulse_anim, &s_pulse);
            lv_anim_set_exec_cb(&s_pulse_anim, pulse_cb);
            lv_anim_set_values(&s_pulse_anim, 55, 100);
            lv_anim_set_time(&s_pulse_anim, CHARGE_MS);
            lv_anim_set_reverse_duration(&s_pulse_anim, CHARGE_MS);
            lv_anim_set_repeat_count(&s_pulse_anim, LV_ANIM_REPEAT_INFINITE);
            lv_anim_start(&s_pulse_anim);
        } else {
            lv_anim_del((void *)&s_pulse, NULL);
            lv_obj_add_flag(s_charge_label, LV_OBJ_FLAG_HIDDEN);
            s_pulse = 100;
        }
    }

    int pct;
    if (charging) {
        pct = (int)s_pulse;              /* 充电时脉冲起伏 */
    } else {
        pct = (mv - 3400) * 100 / (4100 - 3400);   /* 3.4V=0%, 4.1V=100% */
        if (pct < 0) pct = 0;
        if (pct > 100) pct = 100;
    }

    lv_canvas_fill_bg(s_canvas, lv_color_hex(COL_BG), LV_OPA_COVER);
    border_rect(0, 0, 19, 9, COL_OUTLINE);
    fill_rect(20, 3, 21, 6, COL_NUB);

    int fw = (18 * pct) / 100;
    if (fw > 0) fill_rect(1, 2, fw, 7, COL_FILL);

    lv_obj_invalidate(s_canvas);
}

static void battery_timer_cb(lv_timer_t *t)
{
    LV_UNUSED(t);
    battery_redraw();
}

void battery_widget_create(lv_obj_t *parent, const lv_font_t *font)
{
    s_buf = (lv_color_t *)lv_malloc(CV_W * CV_H * sizeof(lv_color_t));
    if (!s_buf) return;

    s_canvas = lv_canvas_create(parent);
    lv_canvas_set_buffer(s_canvas, s_buf, CV_W, CV_H, LV_COLOR_FORMAT_RGB565);
    lv_obj_set_size(s_canvas, CV_W, CV_H);
    lv_obj_align(s_canvas, LV_ALIGN_TOP_RIGHT, -4, 1);

    s_charge_label = lv_label_create(parent);
    lv_label_set_text(s_charge_label, "充电中");
    lv_obj_set_style_text_color(s_charge_label, lv_color_hex(COL_CHG), 0);
    lv_obj_set_style_text_font(s_charge_label, font, 0);
    lv_obj_align_to(s_charge_label, s_canvas, LV_ALIGN_OUT_LEFT_MID, -2, 0);
    lv_obj_add_flag(s_charge_label, LV_OBJ_FLAG_HIDDEN);

    battery_redraw();
    s_timer = lv_timer_create(battery_timer_cb, REFRESH_MS, NULL);
}
