# IronCore: Tactical Armored Warfare Simulator

Детерминированный многопользовательский симулятор бронетанковых сражений с реалистичной физикой, симуляцией экипажа, 3D-баллистикой, 2D-тактическим планшетом и 3D-режимом боя (OpenGL 3.3 / Raylib).

## Экосистема проектов IronCore

Проект построен по модульной архитектуре **Offline Compilers (Python) → Deterministic Runtime (Pure C17)**:

1. **`IronCore` (Pure C17)** — основной репозиторий: авторитативный выделенный сервер (`x86_64` / `ARM64`), общие детерминированные библиотеки (`common/`) и кроссплатформенный 2D/3D-клиент (`client/`).
2. **[IronCore-Editor-DS](https://github.com/yuralamov/ironcore_editor_ds) (Python + PySide6 + OpenGL)** — студия создания и компиляции локаций (импорт DEM/OSM, скульптуринг высот, грунты, застройка, зимние клоны) в формат **Map Bundle v2.0** (`*.icmap`).
3. **[IronCore-Editor-VS]() (планируется)** — студия сборки паспортов бронетехники и модулей (`*.icveh` + `*.glb`), настройки бронирования, Empty-узлов и точек крепления оборудования.
4. **[IronCore-Editor-SS]() (планируется)** — студия компоновки 3D-звуковых банков (`*.icsnd`), настройки кривых затухания, доплеровских/акустических фильтров для закрытых люков и калибров вооружения.

## Структура репозитория
* `common/` — целочисленная математика (`fixed_math.h`), сетевой протокол (`protocol.h`), топография и парсеры (`map_data.h`, `env_objects.h`), 3D-баллистика OBB (`ballistics.h`), симуляция экипажа (`crew_sim.h`), каталог техники (`catalog.h`), атмосфера (`environment.h`).
* `server/` — игровой брокер (`ENet` UDP `:7777`, `30 Hz`), баллистика и полевые операции (`combat_sim.c`, `field_ops.c`), драйвер PostgreSQL/SQLite (`db_driver.c`), загрузчик сценариев (`scenario_loader.c`, `data/battle.ini`), многоуровневый логгер с ротацией (`logger.c`).
* `client/` — абстрактный драйвер рендера (`render_driver.h`), 3D-рендер боя (`render_3d.c`), 2D-планшет (`render_board.c`), Ангар (`render_hangar.c`), физика движения и заносов (`tank_control.c`), 3D-аудио (`sound_engine.c`), конфиги управления и локализации (`controls.ini`, `lang/*.ini`).
* `assets/` — единый справочник объектов окружения (`specs/env_objects.json` v2), бандлы карт (`maps/<name>/`), паспорта и 3D-модели техники (`vehicles/`), модели окружения (`models/env/`), PBR-текстуры (`textures/`), звуковые банки (`sounds/`).
* `doc/` — полная проектная документация (`01` .. `11`).

## Документация проекта
* [doc/01_ARCHITECTURE.md](doc/01_ARCHITECTURE.md) — Архитектура, границы ответственности и контракты данных
* [doc/02_CREW_AND_HANGAR.md](doc/02_CREW_AND_HANGAR.md) — Экипаж, контузия, Ангар, экономика и тыловые базы
* [doc/03_VEHICLE_AND_MODULES.md](doc/03_VEHICLE_AND_MODULES.md) — Бронетехника, модули и контракт `ironcore_vehicle_studio` (`*.icveh`)
* [doc/04_BALLISTICS_AND_TERRAIN.md](doc/04_BALLISTICS_AND_TERRAIN.md) — 3D-баллистика OBB, покрытия дорог `1..9`, лёд и горные гряды
* [doc/05_MAP_DESIGN.md](doc/05_MAP_DESIGN.md) — Спецификация Map Bundle v2.0 (`map.icmap`, `surface_mask.bin`, `splat_map.png`, `tactical_2d.png`)
* [doc/06_3D_AND_ENVIRONMENT.md](doc/06_3D_AND_ENVIRONMENT.md) — 3D-рендер OpenGL 3.3, камеры, шейдеры, свет и контракт `ironcore_sound_studio` (`*.icsnd`)
* [doc/07_INFRASTRUCTURE.md](doc/07_INFRASTRUCTURE.md) — Общая кластерная архитектура и сетевая топология
* [doc/08_WORLD_PHYSICS_AND_ENVIRONMENT.md](doc/08_WORLD_PHYSICS_AND_ENVIRONMENT.md) — Паспорта объектов окружения (`env_objects.json` v2) и формула разрушаемости
* [doc/09_SERVER_GAME_NODE.md](doc/09_SERVER_GAME_NODE.md) — Развёртывание игрового сервера (`ironcore`, `.150`) и многоуровневое логирование с ротацией
* [doc/10_SERVER_DB_NODE.md](doc/10_SERVER_DB_NODE.md) — Развёртывание узла БД PostgreSQL (`ironcore-db`, `.129`)
* [doc/11_SERVER_PROXY_CDN_NODE.md](doc/11_SERVER_PROXY_CDN_NODE.md) — Развёртывание шлюза Nginx (`ironcore-prx`, `.130`), UDP-прокси и структура CDN ассетов

## Дорожная карта (Roadmap)
- [x] **Этапы 1–11 (Ядро v1.2):** детерминированный тикрейт 30 Hz, 4 поста экипажа, контузия, разведка (`DIRECT / RADIO / AUDIO`), тыловые базы, неполная БК с риском детонации, дымовые завесы, остовы, заносы/опрокидывание, стартовый выбор новичка.
- [x] **Этап 12 (3D-драйвер и 3D-баллистика):** `render_driver.h`, переключение 2D/3D (`TAB`), камеры 3-го лица (`F1`), командира (`F2`), прицела наводчика (`F3`), вертикальная наводка ствола (`UP/DOWN`), раскачка подвески, параболическая 3D-траектория с гравитацией, многозонные OBB-хитбоксы корпуса и башни.
- [x] **Этап 13 (Кластерная инфраструктура и бандлы карт):** стенд `PostgreSQL` (`.129`) + `Nginx` (`.130`) + `Game Server` (`.150`), конфиг сценария `server/data/battle.ini`, загрузка карт, штабной планшет и встроенная иконка клиента.
- [ ] **Этап 14 (Синхронизация ядра с Контрактом v2.0 и логирование):**
  - Обновление C-парсера под `format_version=2` (`surface_mask.bin` 16b, покрытия `1..9`, 13-колоночные `[OBSTACLES]`, гибридный лес по `seed`, `env_objects.json` v2 + `env_objects_override.json` и пакет `PACKET_ENV_OBJECT_STATE`).
  - Многоуровневый логгер сервера (`DEBUG..ERROR`) с автоматической ротацией файлов.
- [ ] **Этап 15 (3D-реализм, техника и звук):** PBR-шейдер террейна по `splat_map.png` (`RGBA8888`), загрузчик `.glb` моделей из Blender / `ironcore_vehicle_studio`, скайбокс неба, инстансинг 3D-травы, 3D-аудио по спецификации `*.icsnd` и сценарии боёв.


## Участие в разработке и использование ИИ

Проект открыт для идей, критики и Pull Request'ов — правила оформления кода описаны в [`CONTRIBUTING.md`](CONTRIBUTING.md).

**Примечание:** В написании кода и документировании используются современные ИИ-ассистенты (_я бы один не потянул с такой скоростью_). Контрибьюторы также могут использовать ИИ-инструменты при условии личной проверки и понимания предлагаемого кода.

## Лицензия

Проект распространяется под лицензией **GNU General Public License v3.0 (GPLv3)** — подробности в файле `LICENSE`.
