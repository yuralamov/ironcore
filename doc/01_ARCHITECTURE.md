# 01. Архитектура системы, границы ответственности и контракты данных

## 1. Offline Compilers vs Deterministic Runtime
1. **Оффлайн-редакторы (Python):**
   * **`ironcore_editor_ds`** — компилирует локации в **Map Bundle v2.0** (`map.icmap`, `surface_mask.bin`, `splat_map.png`, `tactical_2d.png`).
   * **`ironcore_editor_vs`** — собирает пакеты бронетехники и модулей (`vehicle.icveh` + `model.glb`).
   * **`ironcore_editor_ss`** — собирает звуковые банки (`sound_bank.icsnd`).
2. **Детерминированный рантайм (Pure C17):**
   * **Сервер (`server/`)** — тикрейт `30 Hz`, целочисленная физика и баллистика (`int32_t` / `int64_t`), авторитативная проверка попаданий, разрушений и экономики, хранение профилей в PostgreSQL (или локальной SQLite).
   * **Клиент (`client/`)** — 2D-планшет (`TAB`) и 3D-режим боя (`F1 / F2 / F3`, OpenGL 3.3 / Raylib) с клиентским предсказанием движения и подвески.

## 2. Порядок поиска ассетов (`common/asset_store.h`)
Все пути настраиваются через `etc/server.ini` (для сервера) и `client/etc/client.ini` (для клиента) без зашитых IP и каталогов в коде:
1. `dev_assets_dir` (`../ironcore_data/ironcore_assets`) — прямой доступ в режиме разработки без сети.
2. `etc_dir` (`./etc` или `./client/etc`) — локальные справочники (`env_objects.json`, `chassis.csv`, `modules.csv`).
3. `cache_dir` (`./var/cache/assets` или `./client/var/cache/assets`) — локальный кэш.
4. `cdn_url` (`https://192.168.0`) — автоматическая докачка недостающего файла в `cache_dir` по HTTPS.

## 3. Сценарии и справочники
* Эталонный базовый справочник `assets/specs/env_objects.json` (`format_version = 2`, 17 плоских самодостаточных объектов) правится в `ironcore`, после проверки копируется в `ironcore_data/ironcore_assets/specs/` и `etc/`.
* Список доступных сценариев хранится в `./etc/battle.ini` (секции `[SCENARIO:<id>]`) и передаётся клиенту в `PACKET_WELCOME`. Последний выбранный сценарий клиент запоминает в `./client/var/last_scenario.txt`.
