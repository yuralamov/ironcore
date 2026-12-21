# IronCore: Tactical Armored Warfare Simulator

Детерминированный многопользовательский симулятор бронетанковых сражений с реалистичной физикой, симуляцией экипажа, 3D-баллистикой, 2D-тактическим планшетом и 3D-режимом боя (OpenGL 3.3 / Raylib).

## Экосистема проектов IronCore

Проект построен по модульной архитектуре **Offline Compilers (Python) → Deterministic Runtime (Pure C17)**:

1. **`ironcore` (Pure C17)** — авторитативный сервер (`x86_64` / `ARM64`), общие детерминированные библиотеки (`common/`) и кроссплатформенный 2D/3D-клиент (`client/`). Рабочие каталоги: Ubuntu `/home/yura/Desktop/myProjects/ironcore`, RPi `/home/yura/ironcore`.
2. **`ironcore_data`** — единое хранилище тяжёлых данных (`ironcore_assets/`: карты, модели `.glb`, PBR-текстуры, панорамы неба, звуки, иконки и справочники). В локальной разработке подключается по относительному пути `../ironcore_data/ironcore_assets`.
3. **`ironcore_editor_ds` (Python + PySide6 + OpenGL)** — редактор и компилятор карт в формат **Map Bundle v2.0**.
4. **`ironcore_editor_vs` (планируется)** — редактор бронетехники и модулей (`*.icveh` + `*.glb`).
5. **`ironcore_editor_ss` (планируется)** — редактор 3D-звуковых банков (`*.icsnd`).

## Структура репозитория
* `assets/` — только минимальные встроенные файлы: `icons/` (`ironcore_logo.{ico,png,svg}`) и эталонный `specs/env_objects.json`.
* `etc/` — конфигурация службы сервера (`server.ini`, `battle.ini`, `chassis.csv`, `modules.csv`, `env_objects.json`). При переезде в системную установку переносится в `/etc/ironcore/`.
* `var/` — изменяемые данные сервера (`cache/assets/`, `db/`, `log/server.log`), в `.gitignore`. Системный аналог: `/var/ironcore/` и `/var/log/ironcore/`.
* `client/etc/` и `client/var/` — автономные настройки (`client.ini`), кэш (`cache/assets/`), логи (`log/`) и последний выбранный сценарий (`last_scenario.txt`) клиента без обращения к системным каталогам.
* `common/`, `server/`, `client/`, `doc/` — исходный код C17 и проектная документация (`01` .. `11`).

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
