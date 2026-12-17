# 05. Спецификация Map Bundle v2.0 и формат локаций

Локации создаются в **`ironcore_editor_ds`** и компилируются в пакет `assets/maps/<map_name>/` для одновременного использования C-сервером и C-клиентом.

## 1. Система координат и единицы измерения
* **Начало координат `(0, 0, 0)`:** геометрический центр карты.
  * `+X` = Восток (`yaw = 0`), `+Y` = Север (`yaw = 16384`), `-X` = Запад (`yaw = 32768`), `-Y` = Юг (`yaw = 49152`), `+Z` = высота над уровнем моря (`Z < 0` — водная гладь).
* **Единицы:** целочисленные миллиметры (`int32_t`, `1 м = 1000 мм`) и дискретные углы (`uint16_t`, `0..65535`).

## 2. Состав пакета карты (`assets/maps/<map_name>/`)
```text
assets/maps/<map_name>/
├── map.icmap                   # Текстовый паспорт, тактика, препятствия, растительность, высоты (format_version=2)
├── surface_mask.bin            # Бинарная маска покрытий 1..9 (16-байтный заголовок ICSM + uint8 массив)
├── splat_map.png               # RGBA8888 весовая маска материалов для 3D-шейдера террейна (1024x1024)
├── tactical_2d.png             # Штабная топографическая карта с изогипсами для 2D-планшета и миникарты (2048x2048)
└── env_objects.json            # (Опционально) Локальный каталог карты: новые объекты (через inherits_from от базовых) и переопределения
```
*Примечание: базовый справочник `assets/specs/env_objects.json` является частью движка (родительский каталог) и в бандл каждой карты не копируется.*

## 3. Структура `map.icmap` (`format_version = 2`)
**Строгое версионирование:** единственная поддерживаемая версия — `format_version=2`. При получении `!= 2` (или отсутствии поля) C-сервер и C-клиент выводят ошибку в `stderr` (`Unsupported format_version=N, expected 2`) и отказываются загружать файл.

1. **`[META]`:**
   * *Обязательные:* `format_version=2`, `name`, `half_width_mm`, `half_height_mm`, `season` (`SUMMER|AUTUMN|WINTER|SPRING`), `default_weather` (`CLEAR|RAIN|SNOW|FOG`), `sector_grid=8`.
   * *Климат и уклоны:* `ambient_temp_c`, `ice_thickness_mm`, `time_of_day` (`MORNING|NOON|EVENING|NIGHT`), `wind_speed_mm_s`, `wind_direction_u16`, `ground_wetness_pct`, `fog_density_pct`, `slope_max_drivable_deg`, `slope_rollover_deg`, `slope_slip_deg`.
   * *Визуальные пресеты редактора (опциональные для 3D-клиента):* `sky_asset` (имя панорамы неба из `assets/sky/`), `base_surface_type`, `base_bundle_key`.
2. **`[TACTICAL]`:**
   * `BASE_ALPHA=min_x_mm,min_y_mm,max_x_mm,max_y_mm`
   * `BASE_BRAVO=min_x_mm,min_y_mm,max_x_mm,max_y_mm`
   * `SPAWN_ALPHA=x_mm,y_mm,yaw_u16` и `SPAWN_BRAVO=x_mm,y_mm,yaw_u16` (при выезде из Ангара сервер выбирает безопасную случайную точку внутри `BASE_*` без домов, деревьев и других машин).
   * `CAPTURE_POINT=id,x_mm,y_mm,radius_mm` (опционально для сценариев захвата).
3. **`[SURFACES]` и `[SURFACES_WINTER]`:**
   * Формат строки: `surface_type, min_x_mm, min_y_mm, max_x_mm, max_y_mm` (коды `1..9`).
   * При зимнем сезоне (`season=WINTER`) редактор применяет приоритет при запекании `surface_mask.bin`:
     1. Зона из `[SURFACES_WINTER]` (позволяет точечно задать незамерзающую полынью `6` или наледь `9`);
     2. Авто-лёд (`5` и `6` из `[SURFACES]` → `9`);
     3. Зона из `[SURFACES]`.
4. **`[OBSTACLES]` (13 колонок, отсортированы по `sector_id` 0..63):**
   `sector_id, asset_id, center_x_mm, center_y_mm, width_mm, length_mm, height_mm, yaw_u16, wall_armor_mm, destructible, state, health_pct, ruins_spawn_delay_sec`
   * *Размеры:* если `width_mm > 0` и `length_mm > 0` — используются размеры экземпляра из `.icmap`; если `0` — берутся дефолтные `footprint_width_mm` / `footprint_length_mm` из `env_objects.json`.
   * *Состояние:* `state=0` (`intact`), `state=1` (`damaged`), `state=2` (`destroyed` — C-клиент сразу использует `lod_files.ruins`, а C-сервер применяет геометрию/броню паспорта `ruins_asset_id`).
5. **`[VEGETATION]` (6 колонок, гибридный лесной массив):**
   `asset_id, center_x_mm, center_y_mm, radius_mm, density_pct, seed`
   * `asset_id` — ссылка на паспорт дерева/куста в `env_objects.json` (оттуда берутся `concealment_summer_pct`, `concealment_winter_pct`, `footprint_radius_mm`, `crush_min_mass_kg`, `lod_files`).
   * C-сервер и C-клиент разворачивают массив в стволы по детерминированному генератору `xorshift32(seed)`.
6. **`[TACTICAL_SYMBOLS]`:**
   `sector_id, symbol_id, center_x_mm, center_y_mm, radius_mm, yaw_u16, team` (инженерные заграждения: противотанковые ежи, надолбы, минные поля).
7. **`[HEIGHTMAP]`:**
   * Шапка: `step_mm`, `cols`, `rows`, затем `rows` строк по `cols` целых мм (сглаженных через `smooth_shorelines`).

## 4. Бинарный формат `surface_mask.bin` (`ICSM`)
* **Заголовок (16 байт, Little-Endian):** `char magic[4]` (`"ICSM"`), `uint32_t cols`, `uint32_t rows`, `uint32_t step_mm`.
* **Тело:** `rows * cols` байт (`uint8_t`) со значениями покрытий `1..9`.

## 5. Текстуры карты (`splat_map.png` и `tactical_2d.png`)
* **`splat_map.png` (`1024×1024`, неподмноженный формат `RGBA8888` без premultiplied alpha):**
  * `R` — трава / лесная подстилка;
  * `G` — пашня / грунтовка / щебень / болото;
  * `B` — асфальт / бетон / каменистые склоны;
  * `A` — влажность / береговая отмель / вода / лёд (`0` = сухая земля, `128..180` = влажный берег/брод, `255` = вода/лёд).
* **`tactical_2d.png` (`2048×2048`, RGBA):** готовая штабная топографическая карта с изогипсами, лесами, дорогами и водоёмами, загружаемая C-клиентом как GPU-текстура (`Texture2D`) для 2D-планшета и миникарты в 3D.

