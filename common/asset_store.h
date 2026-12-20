/**
 * @file asset_store.h
 * @brief Резолвер и локальный кэш ассетов с настройкой путей из etc/server.ini:
 * 1) dev_assets_dir (../ironcore_data/ironcore_assets)
 * 2) etc_dir (./etc — базовые справочники)
 * 3) cache_dir (./var/cache/assets — кэш, пополняемый по HTTPS с ironcore-prx)
 */

#ifndef IRONCORE_ASSET_STORE_H
#define IRONCORE_ASSET_STORE_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <sys/stat.h>

static char g_asset_dev_dir[256]   = "../ironcore_data/ironcore_assets";
static char g_asset_etc_dir[256]   = "./etc";
static char g_asset_cache_dir[256] = "./var/cache/assets";

static inline void asset_store_configure(const char *dev_dir, const char *etc_dir, const char *cache_dir) {
    if (dev_dir && dev_dir[0])     snprintf(g_asset_dev_dir, sizeof(g_asset_dev_dir), "%s", dev_dir);
    if (etc_dir && etc_dir[0])     snprintf(g_asset_etc_dir, sizeof(g_asset_etc_dir), "%s", etc_dir);
    if (cache_dir && cache_dir[0]) snprintf(g_asset_cache_dir, sizeof(g_asset_cache_dir), "%s", cache_dir);
}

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

static inline const char *asset_strip_prefix(const char *rel_path) {
    if (strncmp(rel_path, "assets/", 7) == 0) return rel_path + 7;
    return rel_path;
}

static inline bool asset_ensure_local(const char *rel_path, const char *cdn_url,
                                      char *out_path, size_t out_size) {
    const char *clean = asset_strip_prefix(rel_path);

    snprintf(out_path, out_size, "%s/%s", g_asset_dev_dir, clean);
    if (asset_file_exists(out_path)) return true;

    snprintf(out_path, out_size, "%s/%s", g_asset_etc_dir, clean);
    if (asset_file_exists(out_path)) return true;

    snprintf(out_path, out_size, "%s/%s", g_asset_cache_dir, clean);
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
    char *slash = strrchr(resolved, '/');
    if (slash) *slash = '\0';
    snprintf(out_dir, out_size, "%s", resolved);
    return true;
}

#endif // IRONCORE_ASSET_STORE_H
