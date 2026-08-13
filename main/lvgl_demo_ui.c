/*
 * 验证用 Demo UI：标题 + RGB 三原色色带（验证颜色方向）+ 呼吸动画（验证持续刷新）
 */
#include "lvgl.h"
#include "display/nv3007.h"

/* 呼吸方块动画回调：改变大小并水平居中 */
static void pulse_anim_cb(void *var, int32_t v)
{
    lv_obj_t *obj = (lv_obj_t *)var;
    lv_obj_set_size(obj, v, v);
    lv_obj_set_pos(obj, (NV3007_H_RES - v) / 2, 330);
    lv_obj_set_style_radius(obj, v / 2, 0);
}

void lvgl_demo_ui(lv_display_t *disp)
{
    lv_obj_t *scr = lv_disp_get_scr_act(disp);
    lv_obj_remove_style_all(scr);
    lv_obj_set_style_bg_color(scr, lv_color_hex(0x101418), 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);

    /* 标题 */
    lv_obj_t *title = lv_label_create(scr);
    lv_label_set_text(title, "E-PASS");
    lv_obj_set_style_text_color(title, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_text_font(title, LV_FONT_DEFAULT, 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 16);

    lv_obj_t *sub = lv_label_create(scr);
    lv_label_set_text(sub, "LVGL v9.5.0");
    lv_obj_set_style_text_color(sub, lv_color_hex(0x888888), 0);
    lv_obj_set_style_text_font(sub, LV_FONT_DEFAULT, 0);
    lv_obj_align(sub, LV_ALIGN_TOP_MID, 0, 40);

    /* RGB 三原色色带（若红蓝颠倒，说明需要把 nv3007.c 中 rgb_ele_order 改为 BGR） */
    static const uint32_t rgb[] = { 0xFF0000, 0x00FF00, 0x0000FF };
    static const int32_t ypos[] = { 70, 150, 230 };
    for (int i = 0; i < 3; i++) {
        lv_obj_t *band = lv_obj_create(scr);
        lv_obj_remove_style_all(band);
        lv_obj_set_pos(band, 10, ypos[i]);
        lv_obj_set_size(band, 122, 60);
        lv_obj_set_style_bg_color(band, lv_color_hex(rgb[i]), 0);
        lv_obj_set_style_bg_opa(band, LV_OPA_COVER, 0);
        lv_obj_set_style_radius(band, 8, 0);
    }

    /* 呼吸方块：验证持续刷新 */
    lv_obj_t *pulse = lv_obj_create(scr);
    lv_obj_remove_style_all(pulse);
    lv_obj_set_style_bg_color(pulse, lv_color_hex(0x2ECC71), 0);
    lv_obj_set_style_bg_opa(pulse, LV_OPA_COVER, 0);

    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, pulse);
    lv_anim_set_exec_cb(&a, pulse_anim_cb);
    lv_anim_set_duration(&a, 800);
    lv_anim_set_playback_duration(&a, 800);
    lv_anim_set_repeat_count(&a, LV_ANIM_REPEAT_INFINITE);
    lv_anim_set_values(&a, 40, 90);
    lv_anim_start(&a);
}
