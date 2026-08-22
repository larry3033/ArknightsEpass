/*
 * 中文字体（lv_font_conv 生成的子集位图字体）
 *
 * cn16: 小号 16px（菜单项/动画名/提示文字）
 * cn24: 大号 24px（标题）
 *
 * 覆盖范围: ASCII 0x20-0x7E + UI 全部汉字（2026-08-11 补全：所有 UI 文字无 SD 卡
 * 也不空缺；2026-08-13 补「线」「关」用于设置页「无线」开关；2026-08-21 补
 * 「手机同步简介」用于菜单项/设备信息页）。未覆盖字符
 * （如 SD 里的动画目录名/设备名）由 SD 卡 TTF 回退（/sd/fonts/simhei.ttf）。
 *
 * 重新生成命令（以 cn16 为例）:
 *   lv_font_conv --bpp 4 --size 16 --format lvgl --lv-font-name cn16 \
 *     --lv-include lvgl.h -o main/assets/font_cn_16.c \
 *     --font C:/Windows/Fonts/simhei.ttf -r 0x20-0x7E \
 *     --font C:/Windows/Fonts/simhei.ttf --symbols "不送运箭中友误储碰没听点稍无红接动贴一发指监存间未息数（远议名功图高离力写连白显橙败颜绿较校总置机有√充亮确错扩据身控但用开，距止停已设很信忙占空式表收效圆足可成示协量启默青现碌内）电附交模验就卡对头蓝方输保知绪度入到画列失位近始认色备芯片版本核唯一频率固件线关手机同步简介"
 */
#pragma once

#include "lvgl.h"

extern const lv_font_t cn16;
extern const lv_font_t cn24;
