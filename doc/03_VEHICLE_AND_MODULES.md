# 03. Бронетехника, модули и контракт `ironcore_vehicle_studio` (`*.icveh` + `*.glb`)

Документ определяет текущую математику пересчёта ТТХ при установке модулей и полную спецификацию будущего автономного редактора техники **`ironcore_vehicle_studio`** (Python + PySide6 + OpenGL), который будет готовить 3D-ассеты и паспорта техники для C-движка.

---

## 1. Структура пакета техники (`assets/vehicles/<vehicle_id>/`)
Каждая боевая машина компилируется студией в автономный каталог:
```text
assets/vehicles/t34_85/
├── vehicle.icveh          # Физический паспорт машины, бронирования, слотов и узлов (JSON, format_version=2)
├── model.glb              # 3D-модель техники (glTF 2.0) с обязательной иерархией узлов
├── textures/              # PBR-текстуры (1024x1024 PNG): albedo.png, normal.png, roughness.png, metallic.png, ao.png
└── sights/
    └── gunner_reticle.png # Аутентичная прицельная сетка наводчика для режима F3
```

---

## 2. Конвенция 3D-модели техники из Blender / `ironcore_vehicle_studio` (`model.glb`)
Чтобы C-клиент мог без жёстких координат в коде вращать башню, качать ствол, ставить камеры и прикреплять съёмные модули, в `model.glb` обязательна следующая иерархия узлов:

### 2.1 Меши (Геометрия)
* `hull` — бронекорпус машины (центр в `(0, 0, 0)` на уровне опорной поверхности гусениц/колёс).
* `turret` — вращающаяся башня (дочерний узел `turret_pivot`; отсутствует у безбашенных ПТ-САУ).
* `gun_barrel` — качающаяся часть орудия и маска пушки (дочерний узел `gun_trunnion`).
* `tracks` (или `wheels_fl`, `wheels_fr`, `wheels_rl`, `wheels_rr`) — ходовая часть.

### 2.2 Точки привязки (Empty-узлы)
* `turret_pivot` — ось горизонтального вращения башни (`turret_yaw`).
* `gun_trunnion` — ось цапф вертикального наведения ствола (`gun_pitch`).
* `muzzle_point` — дульный срез ствола (точка старта трассера, вспышки выстрела и дульной волны).
* `gunner_sight_pos` — оптическая ось прицела наводчика (позиция камеры в режиме `F3`).
* `commander_hatch_pos` — базовая позиция командирской башенки (позиция камеры `F2` при закрытом люке; при открытом люке `E` камера поднимается на `+0.85 м` по оси `Z`).
* `smoke_launchers` — точки и векторы отстрела дымовых гранат.
* `mod_mount_0` .. `mod_mount_5` — точки визуального крепления внешних модулей (доп. траки на ВЛД, бревно самовытаскивания, ящики ЗИП, ИК-прожектор «Луна», канистры топлива).

---

## 3. Формат паспорта машины (`vehicle.icveh`, `format_version = 2`)
```json
{
  "format_version": 2,
  "id": "t34_85",
  "display_name": "Т-34-85 (обр. 1944 г.)",
  "vehicle_class": "MEDIUM_TANK",
  "drive_type": "TRACKED",
  "price_pts": 1200,
  "model_glb": "assets/vehicles/t34_85/model.glb",
  "geometry_mm": {
    "hull_half_len": 2950,
    "hull_half_wid": 1500,
    "hull_height": 1600,
    "turret_half_len": 1350,
    "turret_half_wid": 1100,
    "turret_height": 880,
    "clearance": 400
  },
  "mobility": {
    "base_mass_kg": 32000,
    "max_allowed_mass_kg": 35500,
    "engine_power_kw": 368,
    "max_speed_kmh": 54,
    "fuel_capacity_l": 540,
    "battery_ah": 140
  },
  "armor_mm": {
    "hull_front": 45,
    "hull_front_slope_deg": 60,
    "hull_side": 45,
    "hull_rear": 40,
    "turret_front": 90,
    "turret_side": 75,
    "turret_rear": 52
  },
  "armament": {
    "main_caliber_mm": 85,
    "elevation_deg": [-5, 22],
    "ammo_capacity": 55,
    "coax_mg_caliber_mm": 7.62,
    "coax_mg_ammo": 1800,
    "stabilizer": "NONE"
  },
  "sensors": {
    "base_vision_m": 420,
    "base_radio_m": 900,
    "has_night_vision": false,
    "has_thermal": false
  },
  "lights": {
    "has_headlights": true,
    "has_blackout": true,
    "has_ir_searchlight": false
  },
  "allowed_module_categories": ["ARMOR_KIT", "OPTICS", "RADIO", "ENGINE_TUNE", "RECOVERY", "DEFENSE"]
}
```

---

## 4. Механика установки модулей и пересчёта ТТХ (в Ангаре и бою)
У каждой машины есть **6 слотов оборудования (`equipped_mods[0..5]`)**. Установка или снятие модуля в Ангаре (`HANGAR_ACT_TOGGLE_MOD`) мгновенно пересчитывает физические параметры на сервере (`catalog_recalculate_stats`):

1. **Масса и перегруз (`is_overweight`):**
   * Суммарная масса `total_mass_kg = base_mass_kg + sum(mod.mass_kg)`.
   * Если `total_mass_kg > max_allowed_mass_kg` (например, навесили экраны + тяжёлый отвал на лёгкое шасси) — выставляется флаг перегруза: падает максимальная скорость, растёт расход топлива и увеличивается риск увязнуть в болоте/глубоком снегу.
2. **Энергобаланс (`net_power_w` и заряд АКБ):**
   * Генератор двигателя вырабатывает мощность только при работающем двигателе (`STATE_FLAG_ENGINE_RUNNING`).
   * Активные потребители (рация `U`, тепловизор `T`, фары `L`, ИК-прожектор) потребляют ватты (`power_draw_w`). Если двигатель заглушен в засаде, потребители разряжают АКБ (`battery_ah`), а на морозе (`ambient_temp_c <= -15°C`) разряд ускоряется на `25%`.
3. **Визуализация модулей в 3D:**
   * При загрузке техники в 3D-клиенте сервер передаёт массив `equipped_mods[0..5]` (в `PacketHangarSync` и `IntelContact`).
   * Клиент подгружает 3D-модель модуля (`assets/models/modules/<mod_id>.glb`) и привязывает её матрицу трансформации к соответствующему Empty-узлу `mod_mount_0..5` на корпусе или башне танка.

