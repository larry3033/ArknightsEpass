/*
 * font_loader.h - 从 Flash 分区 MMAP 加载全 GB2312 字库
 *
 * 多核用法：
 *   1. 创建独立任务（建议绑 CPU1）调用 font_loader_init()
 *   2. 主线程需要字体前调用 font_loader_wait_ready() 阻塞等待
 *   3. font_loader_get_16/24() 获取字体指针（失败返回 NULL，应回退子集字库）
 */
#pragma once

#include "lvgl.h"

/**
 * @brief 从 Flash MMAP 加载字库（耗时 ~16s，适合在独立任务中调用）
 */
void font_loader_init(void);

/**
 * @brief 阻塞等待字库加载完成（font_loader_init 内部创建同步对象）
 */
void font_loader_wait_ready(void);

/** @brief 获取 16px 全 GB2312 字体（失败时返回 NULL） */
const lv_font_t *font_loader_get_16(void);

/** @brief 获取 24px 全 GB2312 字体（失败时返回 NULL） */
const lv_font_t *font_loader_get_24(void);
