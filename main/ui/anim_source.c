/*
 * anim_source.c - 动画组数据源（实机版）
 *
 * 动画来源有两种：
 *   1. flash 内嵌（EMBED_FILES intro.mjpeg + loop.mjpeg），仅 1 个默认条目
 *   2. SD 卡文件 — anim_source_init() 扫描 /sd/ 子目录，自动发现动画
 *
 * Flash 约定：
 *   intro.mjpeg  → 入场动画（只播 1 次）
 *   loop.mjpeg   → 循环动画（无限循环）
 *
 * SD 卡扫描逻辑：
 *   遍历 /sd/ 一级子目录，若目录内存在 loop.mjpeg（或旧格式 test_anim.mjpeg）
 *   则视为一个动画条目（目录名 = 动画名）。
 *   若同时存在 intro.mjpeg 则作为入场动画。
 *
 * SD 卡由 sd_card 模块统一挂载（app_main 启动时挂载，永不卸载）。
 */
#include "anim_source.h"
#include "sd_card.h"
#include <stddef.h>
#include <stdbool.h>
#include <string.h>
#include <stdlib.h>
#include <dirent.h>
#include <sys/stat.h>
#include "esp_log.h"

static const char *TAG = "anim_src";

#define SD_LOOP_FILE    "loop.mjpeg"
#define SD_INTRO_FILE   "intro.mjpeg"
#define SD_LEGACY_FILE  "test_anim.mjpeg"   /* 旧格式兼容：无 intro */
#define MAX_SD_ANIMS    32

/* ---- flash 默认条目（仅 1 个）---- */
static const char *s_default_name   = "\xe5\xbc\x80\xe6\x9c\xba\xe9\xbb\x98\xe8\xae\xa4";  /* UTF-8: 开机默认 */
static bool        s_default_intro  = true;

/* ---- SD 卡动态条目 ---- */
typedef struct {
    char *name;          /*!< 动画名称（目录名，malloc） */
    char *loop_path;     /*!< 循环动画路径（malloc，一定有） */
    char *intro_path;    /*!< 入场动画路径（malloc，可为 NULL） */
} sd_entry_t;

static sd_entry_t s_sd_entries[MAX_SD_ANIMS];
static int        s_sd_count = 0;

/** 检查文件是否存在 */
static bool file_exists(const char *path)
{
    struct stat st;
    return stat(path, &st) == 0 && S_ISREG(st.st_mode);
}

/** 在 dir_path 下查找循环文件：优先 loop.mjpeg，回退 test_anim.mjpeg */
static bool find_loop_file(const char *dir_path, char *out, size_t out_size)
{
    int n = snprintf(out, out_size, "%s/%s", dir_path, SD_LOOP_FILE);
    if (n < 0 || n >= (int)out_size) return false;
    if (file_exists(out)) return true;

    /* 回退旧格式 */
    n = snprintf(out, out_size, "%s/%s", dir_path, SD_LEGACY_FILE);
    if (n < 0 || n >= (int)out_size) return false;
    return file_exists(out);
}

/** 扫描 /sd/ 一级子目录，发现动画（loop.mjpeg 或 test_anim.mjpeg） */
static void scan_sd(void)
{
    /* SD 卡由 app_main 统一挂载，此处直接扫描 */
    if (!sd_card_is_mounted()) {
        ESP_LOGW(TAG, "SD not mounted, only default flash animation");
        return;
    }

    DIR *dir = opendir(SD_MOUNT_POINT);
    if (!dir) {
        ESP_LOGW(TAG, "opendir /sd failed");
        return;
    }

    struct dirent *entry;
    while ((entry = readdir(dir)) != NULL && s_sd_count < MAX_SD_ANIMS) {
        if (strcmp(entry->d_name, ".") == 0 ||
            strcmp(entry->d_name, "..") == 0) continue;

        /* 用 stat 确认是目录（FATFS 可能不填 d_type） */
        char dir_path[260];
        int n = snprintf(dir_path, sizeof(dir_path),
                         "%s/%s", SD_MOUNT_POINT, entry->d_name);
        if (n < 0 || n >= (int)sizeof(dir_path)) continue;

        struct stat dir_st;
        if (stat(dir_path, &dir_st) != 0 || !S_ISDIR(dir_st.st_mode)) continue;

        /* 查找循环文件（loop.mjpeg 或 test_anim.mjpeg） */
        char loop_path[260];
        if (!find_loop_file(dir_path, loop_path, sizeof(loop_path))) continue;

        /* 检查是否有入场文件 */
        char intro_path[260];
        bool has_intro = false;
        n = snprintf(intro_path, sizeof(intro_path),
                     "%s/%s", dir_path, SD_INTRO_FILE);
        if (n > 0 && n < (int)sizeof(intro_path) && file_exists(intro_path)) {
            has_intro = true;
        }

        /* 记录条目 */
        s_sd_entries[s_sd_count].name       = strdup(entry->d_name);
        s_sd_entries[s_sd_count].loop_path  = strdup(loop_path);
        s_sd_entries[s_sd_count].intro_path = has_intro ? strdup(intro_path) : NULL;
        if (!s_sd_entries[s_sd_count].name ||
            !s_sd_entries[s_sd_count].loop_path) {
            free(s_sd_entries[s_sd_count].name);
            free(s_sd_entries[s_sd_count].loop_path);
            free(s_sd_entries[s_sd_count].intro_path);
            continue;
        }
        ESP_LOGI(TAG, "found SD anim [%d]: \"%s\"%s", s_sd_count,
                 s_sd_entries[s_sd_count].name,
                 has_intro ? " (has intro)" : "");
        s_sd_count++;
    }
    closedir(dir);
    ESP_LOGI(TAG, "scan done: 1 flash + %d SD = %d total",
              s_sd_count, 1 + s_sd_count);
}

void anim_source_init(void)
{
    scan_sd();
}

void anim_source_rescan(void)
{
    for (int i = 0; i < s_sd_count; i++) {
        free(s_sd_entries[i].name);
        free(s_sd_entries[i].loop_path);
        free(s_sd_entries[i].intro_path);
    }
    s_sd_count = 0;
    ESP_LOGI(TAG, "rescan SD anims");
    scan_sd();
}

int anim_source_get_count(void)
{
    return 1 + s_sd_count;
}

const char *anim_source_get_name(int idx)
{
    if (idx < 0) return "";
    if (idx == 0) return s_default_name;
    idx -= 1;
    if (idx < s_sd_count) return s_sd_entries[idx].name;
    return "";
}

const char *anim_source_get_path(int idx)
{
    if (idx < 0) return NULL;
    if (idx == 0) return "flash";
    idx -= 1;
    if (idx < s_sd_count) return s_sd_entries[idx].loop_path;
    return NULL;
}

const char *anim_source_get_intro_path(int idx)
{
    if (idx < 0) return NULL;
    if (idx == 0) return s_default_intro ? "flash_intro" : NULL;
    idx -= 1;
    if (idx < s_sd_count) return s_sd_entries[idx].intro_path;
    return NULL;
}

bool anim_source_has_intro(int idx)
{
    return anim_source_get_intro_path(idx) != NULL;
}
