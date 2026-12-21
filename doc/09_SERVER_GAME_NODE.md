# 09. Узел игрового сервера (`ironcore`, `192.168.0.150`) и логирование

Рабочий каталог на Raspberry Pi 4 (Debian ARM64): `/home/yura/ironcore`. Код синхронизируется с рабочей станции (`192.168.0.200`) через `git pull`.

## 1. Сборка
```bash
sudo apt update && sudo apt install -y clang make pkg-config curl libenet-dev libpq-dev libsqlite3-dev ufw
cd /home/yura/ironcore
make -C server clean && make -C server DB=postgres
```

## 2. Конфигурация службы (`./etc/server.ini` и `./etc/battle.ini`)
Все параметры задаются текстовыми файлами; изменение параметров не требует перекомпиляции — достаточно перезапуска службы. При переходе на системную установку префиксы `./etc` и `./var` заменяются на `/etc/ironcore`, `/var/ironcore` и `/var/log/ironcore`.

```ini
[PATHS]
etc_dir=./etc
scenarios_file=./etc/battle.ini
dev_assets_dir=../ironcore_data/ironcore_assets
cache_dir=./var/cache/assets
log_dir=./var/log
log_file=server.log

[NETWORK]
bind_host=0.0.0.0
port=7777
cdn_url=https://192.168.0

[DATABASE]
driver=POSTGRES
conn_str=host=192.168.0.129 port=5432 dbname=ironcore_db user=ironcore password=ironcore_secret_pass connect_timeout=5

[LOGGING]
min_level=INFO
max_file_size_mb=5
max_backup_files=5
```

Каталог сценариев `./etc/battle.ini` (каталог `server/data/` упразднён):
```ini
[SCENARIO:edenbridge_endless]
name=Edenbridge_Endless
mode=ENDLESS
map_bundle=maps/Edenbridge
time_mode=UTC
fixed_hour=14
weather_mode=DYNAMIC
time_limit_sec=0
score_limit=0
victory_bonus_pts=0
friendly_fire=1
```

## 3. Системная служба `systemd` (`/etc/systemd/system/ironcore.service`)
```ini
[Unit]
Description=IronCore Authoritative Game Server
After=network-online.target
Wants=network-online.target

[Service]
Type=simple
User=yura
WorkingDirectory=/home/yura/ironcore
ExecStart=/home/yura/ironcore/server/ironcore_server ./etc/server.ini
Restart=on-failure
RestartSec=3

[Install]
WantedBy=multi-user.target
```
Управление: `sudo systemctl restart ironcore`, `sudo systemctl status ironcore`, `journalctl -u ironcore -f`.

## 4. Логирование
Журнал пишется в `log_dir/log_file` (`./var/log/server.log`). Запланированные уровни важности: `DEBUG`, `INFO`, `COMBAT`, `ANTICHEAT`, `WARN`, `ERROR` с фильтрацией по `min_level` и ротацией по `max_file_size_mb` и `max_backup_files`.
