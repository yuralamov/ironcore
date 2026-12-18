/**
 * @file env_objects.h
 * @brief Парсер паспортов объектов окружения (assets/specs/env_objects.json v2)
 * и локальных переопределений карты (assets/maps/<map>/env_objects.json).
 */

#ifndef IRONCORE_ENV_OBJECTS_H
#define IRONCORE_ENV_OBJECTS_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>

#define MAX_ENV_OBJECT_SPECS 128

typedef enum {
    ENV_CAT_TREE       = 1,
    ENV_CAT_VEGETATION = 2,
    ENV_CAT_ROCK       = 3,
    ENV_CAT_WALL       = 4,
    ENV_CAT_BUILDING   = 5,
    ENV_CAT_DEBRIS     = 6
} EnvObjectCategory;

typedef enum {
    FOOTPRINT_POINT  = 1,
    FOOTPRINT_CIRCLE = 2,
    FOOTPRINT_BOX    = 3
} EnvFootprintShape;

typedef struct {
    char asset_id[48];
    EnvObjectCategory category;
    EnvFootprintShape footprint_shape;
    int32_t footprint_radius_mm;
    int32_t footprint_width_mm;
    int32_t footprint_length_mm;
    int32_t height_mm;
    int32_t required_vehicle_clearance_mm;

    int32_t mass_kg;
    int32_t structural_hp;
    int32_t wall_armor_mm;
    int32_t penetration_loss_mm;

    bool triggers_heat_fuze;
    bool ignitable;
    bool thermal_destructible;
    bool destructible;

    int32_t crush_min_mass_kg;
    int32_t crush_min_speed_kmh;
    char ruins_asset_id[48];

    char material[16];
    char sound_profile[16];
    char lod0_path[128];
    char lod1_path[128];
    char ruins_path[128];

    uint8_t concealment_summer_pct;
    uint8_t concealment_winter_pct;
    uint8_t thermal_block_pct;
    uint8_t sound_dampen_pct;
    uint8_t radio_shielding_pct;
} EnvObjectSpec;

typedef struct {
    uint16_t count;
    EnvObjectSpec specs[MAX_ENV_OBJECT_SPECS];
} EnvObjectCatalog;

static inline const EnvObjectSpec *env_catalog_find(const EnvObjectCatalog *cat, const char *asset_id) {
    if (!cat || !asset_id || !asset_id[0]) return NULL;
    for (uint16_t i = 0; i < cat->count; i++) {
        if (strcmp(cat->specs[i].asset_id, asset_id) == 0) return &cat->specs[i];
    }
    return NULL;
}

static inline const EnvObjectSpec *env_catalog_find_or_fallback(const EnvObjectCatalog *cat, const char *asset_id) {
    const EnvObjectSpec *s = env_catalog_find(cat, asset_id);
    if (s) return s;
    return env_catalog_find(cat, "rubble_default");
}

static inline bool json_extract_int(const char *blk, const char *key, int32_t *out) {
    char pat[64];
    snprintf(pat, sizeof(pat), "\"%s\"", key);
    const char *p = strstr(blk, pat);
    if (!p) return false;
    p = strchr(p + strlen(pat), ':');
    if (!p) return false;
    *out = (int32_t)strtol(p + 1, NULL, 10);
    return true;
}

static inline bool json_extract_bool(const char *blk, const char *key, bool *out) {
    char pat[64];
    snprintf(pat, sizeof(pat), "\"%s\"", key);
    const char *p = strstr(blk, pat);
    if (!p) return false;
    p = strchr(p + strlen(pat), ':');
    if (!p) return false;
    while (*p == ':' || *p == ' ' || *p == '\t') p++;
    if (strncmp(p, "true", 4) == 0)  { *out = true;  return true; }
    if (strncmp(p, "false", 5) == 0) { *out = false; return true; }
    return false;
}

static inline bool json_extract_str(const char *blk, const char *key, char *out, size_t max_len) {
    char pat[64];
    snprintf(pat, sizeof(pat), "\"%s\"", key);
    const char *p = strstr(blk, pat);
    if (!p) return false;
    p = strchr(p + strlen(pat), ':');
    if (!p) return false;
    p = strchr(p + 1, '"');
    if (!p) return false;
    p++;
    const char *end = strchr(p, '"');
    if (!end) return false;
    size_t len = (size_t)(end - p);
    if (len >= max_len) len = max_len - 1;
    memcpy(out, p, len);
    out[len] = '\0';
    return true;
}

static inline void env_parse_single_spec(EnvObjectCatalog *cat, const char *id, const char *blk, bool allow_inherit) {
    EnvObjectSpec spec;
    memset(&spec, 0, sizeof(spec));
    snprintf(spec.asset_id, sizeof(spec.asset_id), "%s", id);
    spec.category = ENV_CAT_BUILDING;
    spec.footprint_shape = FOOTPRINT_BOX;

    char parent_id[48] = {0};
    if (allow_inherit && json_extract_str(blk, "inherits_from", parent_id, sizeof(parent_id)) && parent_id[0]) {
        const EnvObjectSpec *parent = env_catalog_find(cat, parent_id);
        if (parent) {
            spec = *parent;
            snprintf(spec.asset_id, sizeof(spec.asset_id), "%s", id);
        }
    }

    char tmp[32] = {0};
    if (json_extract_str(blk, "category", tmp, sizeof(tmp))) {
        if (strcmp(tmp, "TREE") == 0)            spec.category = ENV_CAT_TREE;
        else if (strcmp(tmp, "VEGETATION") == 0) spec.category = ENV_CAT_VEGETATION;
        else if (strcmp(tmp, "ROCK") == 0)       spec.category = ENV_CAT_ROCK;
        else if (strcmp(tmp, "WALL") == 0)       spec.category = ENV_CAT_WALL;
        else if (strcmp(tmp, "DEBRIS") == 0)     spec.category = ENV_CAT_DEBRIS;
        else                                     spec.category = ENV_CAT_BUILDING;
    }
    if (json_extract_str(blk, "footprint_shape", tmp, sizeof(tmp))) {
        if (strcmp(tmp, "point") == 0)       spec.footprint_shape = FOOTPRINT_POINT;
        else if (strcmp(tmp, "circle") == 0) spec.footprint_shape = FOOTPRINT_CIRCLE;
        else                                 spec.footprint_shape = FOOTPRINT_BOX;
    }

    int32_t v = 0;
    if (json_extract_int(blk, "footprint_radius_mm", &v))           spec.footprint_radius_mm = v;
    if (json_extract_int(blk, "footprint_width_mm", &v))            spec.footprint_width_mm = v;
    if (json_extract_int(blk, "footprint_length_mm", &v))           spec.footprint_length_mm = v;
    if (json_extract_int(blk, "height_mm", &v))                     spec.height_mm = v;
    if (json_extract_int(blk, "required_vehicle_clearance_mm", &v)) spec.required_vehicle_clearance_mm = v;
    if (json_extract_int(blk, "mass_kg", &v))                       spec.mass_kg = v;
    if (json_extract_int(blk, "structural_hp", &v))                 spec.structural_hp = v;
    if (json_extract_int(blk, "wall_armor_mm", &v))                 spec.wall_armor_mm = v;
    if (json_extract_int(blk, "penetration_loss_mm", &v))           spec.penetration_loss_mm = v;
    if (json_extract_int(blk, "crush_min_mass_kg", &v))             spec.crush_min_mass_kg = v;
    if (json_extract_int(blk, "crush_min_speed_kmh", &v))           spec.crush_min_speed_kmh = v;

    json_extract_bool(blk, "triggers_heat_fuze", &spec.triggers_heat_fuze);
    json_extract_bool(blk, "ignitable", &spec.ignitable);
    json_extract_bool(blk, "thermal_destructible", &spec.thermal_destructible);
    json_extract_bool(blk, "destructible", &spec.destructible);

    json_extract_str(blk, "ruins_asset_id", spec.ruins_asset_id, sizeof(spec.ruins_asset_id));
    json_extract_str(blk, "material", spec.material, sizeof(spec.material));
    json_extract_str(blk, "sound_profile", spec.sound_profile, sizeof(spec.sound_profile));
    json_extract_str(blk, "lod0", spec.lod0_path, sizeof(spec.lod0_path));
    json_extract_str(blk, "lod1", spec.lod1_path, sizeof(spec.lod1_path));
    json_extract_str(blk, "ruins", spec.ruins_path, sizeof(spec.ruins_path));

    if (json_extract_int(blk, "concealment_summer_pct", &v)) spec.concealment_summer_pct = (uint8_t)v;
    if (json_extract_int(blk, "concealment_winter_pct", &v)) spec.concealment_winter_pct = (uint8_t)v;
    if (json_extract_int(blk, "thermal_block_pct", &v))      spec.thermal_block_pct = (uint8_t)v;
    if (json_extract_int(blk, "sound_dampen_pct", &v))       spec.sound_dampen_pct = (uint8_t)v;
    if (json_extract_int(blk, "radio_shielding_pct", &v))    spec.radio_shielding_pct = (uint8_t)v;

    // Обновление существующего или добавление нового
    for (uint16_t i = 0; i < cat->count; i++) {
        if (strcmp(cat->specs[i].asset_id, id) == 0) {
            cat->specs[i] = spec;
            return;
        }
    }
    if (cat->count < MAX_ENV_OBJECT_SPECS) {
        cat->specs[cat->count++] = spec;
    }
}

static inline bool env_catalog_load_file(EnvObjectCatalog *cat, const char *path, bool allow_inherit) {
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    fseek(f, 0, SEEK_END);
    long fsize = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (fsize <= 0 || fsize > 1024 * 1024) { fclose(f); return false; }

    char *buf = (char *)malloc((size_t)fsize + 1);
    if (!buf) { fclose(f); return false; }
    size_t rd = fread(buf, 1, (size_t)fsize, f);
    buf[rd] = '\0';
    fclose(f);

    int32_t fmt_ver = 0;
    if (!json_extract_int(buf, "format_version", &fmt_ver) || fmt_ver != 2) {
        fprintf(stderr, "[ENV_SPEC] Error: %s has unsupported format_version=%d (expected 2)\n", path, fmt_ver);
        free(buf);
        return false;
    }

    const char *objs = strstr(buf, "\"objects\"");
    if (!objs) { free(buf); return false; }
    const char *p = strchr(objs, '{');
    if (!p) { free(buf); return false; }
    p++;

    while (*p) {
        const char *q1 = strchr(p, '"');
        if (!q1) break;
        const char *q2 = strchr(q1 + 1, '"');
        if (!q2) break;

        char key[48] = {0};
        size_t klen = (size_t)(q2 - (q1 + 1));
        if (klen >= sizeof(key)) klen = sizeof(key) - 1;
        memcpy(key, q1 + 1, klen);

        const char *b_start = strchr(q2 + 1, '{');
        if (!b_start) break;
        int depth = 1;
        const char *cur = b_start + 1;
        while (*cur && depth > 0) {
            if (*cur == '{') depth++;
            else if (*cur == '}') depth--;
            cur++;
        }
        if (depth != 0) break;

        size_t blen = (size_t)(cur - b_start);
        char *blk = (char *)malloc(blen + 1);
        if (blk) {
            memcpy(blk, b_start, blen);
            blk[blen] = '\0';
            env_parse_single_spec(cat, key, blk, allow_inherit);
            free(blk);
        }
        p = cur;
    }

    free(buf);
    return true;
}

#endif // IRONCORE_ENV_OBJECTS_H
