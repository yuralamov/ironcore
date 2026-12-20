/**
 * @file asset_store.h
 * @brief Единый поиск и локальное кэширование ассетов:
 * 1) ../ironcore_data/ironcore_assets/ (dev)
 * 2) assets/ (встроенные specs/ и icons/)
 * 3) cache/assets/ (локальный кэш, пополняемый по HTTPS с ironcore-prx)
 */

#ifndef IRONCORE_ASSET_STORE_H
#define IRONCORE_ASSET_STORE_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <sys/stat.h>

#define ASSET_DEV_ROOT   "../ironcore_data/ironcore_assets"
#define ASSET_REPO_ROOT  "assets"
#define ASSET_CACHE_ROOT "cache/assets"

static inline bool asset_file_exists(const char *path) {
    struct stat st;
    return (path && path[0] && stat(path, &st) == 0 && S_ISREG(st.st_mode));
}

static inline void asset_mkdir_parents(const char *filepath) {
    char tmp[512];
    snprintf(tmp, sizeof(tmp), "%s", filepath);
    for (char *p = tmp + 1; *p; p++) {
        if (*p == '/') {
            *p = '\0';
            mkdir(tmp, 0755);
            *p = '/';
        }
    }
}

/** @brief Убирает ведущий префикс "assets/", если путь пришёл из battle.ini или JSON */
static inline const char *asset_strip_prefix(const char *rel_path) {
    if (strncmp(rel_path, "assets/", 7) == 0) return rel_path + 7;
    return rel_path;
}

/** @brief Находит файл локально или скачивает с cdn_url в cache/assets/<rel_path> */
static inline bool asset_ensure_local(const char *rel_path, const char *cdn_url,
                                      char *out_path, size_t out_size) {
    const char *clean = asset_strip_prefix(rel_path);

    snprintf(out_path, out_size, "%s/%s", ASSET_DEV_ROOT, clean);
    if (asset_file_exists(out_path)) return true;

    snprintf(out_path, out_size, "%s/%s", ASSET_REPO_ROOT, clean);
    if (asset_file_exists(out_path)) return true;

    snprintf(out_path, out_size, "%s/%s", ASSET_CACHE_ROOT, clean);
    if (asset_file_exists(out_path)) return true;

    if (!cdn_url || !cdn_url[0]) return false;

    asset_mkdir_parents(out_path);
    char cmd[1024];
    snprintf(cmd, sizeof(cmd),
             "curl -fsSLk --connect-timeout 5 \"%s/%s\" -o \"%s.part\" && mv \"%s.part\" \"%s\"",
             cdn_url, clean, out_path, out_path, out_path);
    if (system(cmd) == 0 && asset_file_exists(out_path)) {
        printf("[ASSET] Downloaded from CDN: %s -> %s\n", clean, out_path);
        return true;
    }
    remove(out_path);
    return false;
}

/** @brief Гарантирует наличие полного комплекта карты (4 обязательных файла) */
static inline bool asset_ensure_map_bundle(const char *map_rel_dir, const char *cdn_url,
                                           char *out_dir, size_t out_size) {
    const char *clean = asset_strip_prefix(map_rel_dir);
    static const char *files[4] = {
        "map.icmap", "surface_mask.bin", "splat_map.png", "tactical_2d.png"
    };
    char resolved[512] = {0};

    for (int i = 0; i < 4; i++) {
        char rel[256];
        snprintf(rel, sizeof(rel), "%s/%s", clean, files[i]);
        if (!asset_ensure_local(rel, cdn_url, resolved, sizeof(resolved))) {
            return false;
        }
    }
    /* Берём родительскую папку последнего найденного файла */
    char *slash = strrchr(resolved, '/');
    if (slash) *slash = '\0';
    snprintf(out_dir, out_size, "%s", resolved);
    return true;
}

#endif // IRONCORE_ASSET_STORE_H
