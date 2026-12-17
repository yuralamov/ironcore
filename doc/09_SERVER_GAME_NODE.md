# 09. Узел игрового сервера (`ironcore`, `192.168.0.150`) и система логирования

Документ описывает развёртывание, конфигурацию и эксплуатацию авторитативного игрового сервера **IronCore** на базе **Raspberry Pi 4 (Debian ARM64)** или любого Linux x86_64 сервера.

---

## 1. Подготовка и сборка на сервере (`192.168.0.150`)
```bash
sudo apt update
sudo apt install -y clang make pkg-config libenet-dev libpq-dev libsqlite3-dev ufw

cd ~/ironcore
make -C server clean && make -C server DB=postgres
```
* Для автономной отладки без PostgreSQL поддерживается сборка с локальной SQLite: `make -C server clean && make -C server`.

---

## 2. Конфигурация сценария и сервера (`server/data/battle.ini`)
Все параметры запуска сервера вынесены в INI-файл (путь передаётся аргументом при запуске, по умолчанию `server/data/battle.ini`):

```ini
[SCENARIO]
name=Edenbridge_Endless
mode=ENDLESS
map_bundle=assets/maps/Edenbridge
cdn_url=https://192.168.0

[ENVIRONMENT]
time_mode=UTC
fixed_hour=14
weather_mode=DYNAMIC

[RULES]
time_limit_sec=0
score_limit=0
victory_bonus_pts=0
friendly_fire=1

[DATABASE]
driver=POSTGRES
conn_str=host=192.168.0.129 port=5432 dbname=ironcore_db user=ironcore password=ironcore_secret_pass connect_timeout=5

[LOGGING]
log_dir=server/logs
log_file=ironcore.log
min_level=INFO
max_file_size_mb=5
max_backup_files=5
```

---

## 3. Архитектура многоуровневого логирования и ротации (`server/logger.c`)

Поскольку игровой сервер работает на Raspberry Pi (часто с SD-картой или ограниченным дисковым пространством) с тикрейтом `30 Hz`, система логирования спроектирована с жёстким контролем объёма и фильтрацией:

### 3.1 Уровни важности (`LogLevel`)

| Уровень | Код | Назначение | Пишется в продакшене (`min_level=INFO`) |
| :--- | :---: | :--- | :---: |
| **`LOG_DEBUG`** | `0` | Детальная трассировка тиков, пакетов, OBB-попаданий и парсинга | Нет (только при отладке) |
| **`LOG_INFO`** | `1` | Старт/остановка сервера, входы/выходы игроков, выезд в бой, загрузка карт | **Да** |
| **`LOG_COMBAT`** | `2` | Выстрелы, пробития, рикошеты, детонация БК, уничтожение техники и зданий | **Да** |
| **`LOG_ANTICHEAT`** | `3` | Срабатывания валидатора скорости, телепортов, невозможных углов наводки | **Да** |
| **`LOG_WARN`** | `4` | Потеря пакетов, высокий пинг клиента, предупреждения конфигурации | **Да** |
| **`LOG_ERROR`** | `5` | Ошибки подключения к PostgreSQL, повреждение файлов карт, сбои сокетов | **Да** |

### 3.2 Механизм автоматической ротации логов
1. **Проверка размера при записи:** перед записью очередной строки логгер проверяет текущий счётчик записанных байт `current_bytes` (без дорогого системного вызова `stat()` на каждую строку).
2. **Сдвиг архивных копий (`max_file_size_mb = 5`, `max_backup_files = 5`):**
   * Как только размер `server/logs/ironcore.log` достигает `5 МБ` (`5 242 880` байт), текущий файл закрывается (`fclose`).
   * Самый старый файл `ironcore.log.5` удаляется (`remove`).
   * Существующие архивы сдвигаются по цепочке (`rename`): `ironcore.log.4` → `ironcore.log.5`, ..., `ironcore.log` → `ironcore.log.1`.
   * Открывается новый чистый `server/logs/ironcore.log`, и счётчик `current_bytes` сбрасывается в `0`.
   * Максимальный суммарный объём логов на диске гарантированно не превышает `(max_backup_files + 1) × max_file_size_mb = 30 МБ`.

---

## 4. Фаервол и автозапуск (`systemd`)
1. **Настройка фаервола (`ufw`) на `192.168.0.150`:**
   ```bash
   sudo ufw allow from 192.168.0.130 to any port 7777 proto udp
   sudo ufw allow from 192.168.0.200 to any port 7777 proto udp
   sudo ufw allow ssh
   sudo ufw enable
   ```
2. **Юнит-файл `/etc/systemd/system/ironcore.service`:**
   ```ini
   [Unit]
   Description=IronCore Authoritative Game Server
   After=network.target

   [Service]
   Type=simple
   User=yura
   WorkingDirectory=/home/yura/ironcore
   ExecStart=/home/yura/ironcore/server/ironcore_server /home/yura/ironcore/server/data/battle.ini
   Restart=on-failure
   RestartSec=3

   [Install]
   WantedBy=multi-user.target
   ```
