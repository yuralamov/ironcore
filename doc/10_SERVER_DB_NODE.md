# 10. Узел базы данных PostgreSQL (`ironcore-db`, `192.168.0.129`)

Документ описывает развёртывание, настройку безопасности, схему данных и эксплуатацию выделенного сервера СУБД **PostgreSQL** на базе **Debian 13 (Trixie) netinst** (`2 core / 2 GB RAM / 32 GB SSD`, IP `192.168.0.129/24`).

---

## 1. Установка PostgreSQL и создание базы `ironcore_db`
Выполняется на ВМ `192.168.0.129` под учётной записью `root` (или через `su -`):
```bash
apt update && apt upgrade -y
apt install -y postgresql postgresql-client ufw

su - postgres -c "psql -c \"CREATE USER ironcore WITH PASSWORD 'ironcore_secret_pass';\""
su - postgres -c "psql -c \"CREATE DATABASE ironcore_db OWNER ironcore ENCODING 'UTF8';\""
su - postgres -c "psql -c \"GRANT ALL PRIVILEGES ON DATABASE ironcore_db TO ironcore;\""
```

---

## 2. Сетевая настройка и фаервол (доступ только от `192.168.0.150`)
1. В файле `/etc/postgresql/17/main/postgresql.conf` (номер версии `16` или `17` зависит от репозитория):
   ```ini
   listen_addresses = '127.0.0.1,192.168.0.129'
   max_connections = 50
   shared_buffers = 512MB
   ```
2. В конец файла `/etc/postgresql/17/main/pg_hba.conf` добавьте правило аутентификации только с IP игрового сервера (и при необходимости с рабочей станции администратора `192.168.0.200` для DBeaver):
   ```text
   host    ironcore_db     ironcore        192.168.0.150/32        scram-sha-256
   host    ironcore_db     ironcore        192.168.0.200/32        scram-sha-256
   ```
3. Перезапустите службу и закройте порт `5432` на уровне ОС:
   ```bash
   systemctl restart postgresql
   ufw allow from 192.168.0.150 to any port 5432 proto tcp
   ufw allow from 192.168.0.200 to any port 5432 proto tcp
   ufw allow ssh
   ufw enable
   ```

---

## 3. Схема базы данных (`ironcore_db`)
При первом подключении игровой сервер (`server/db_driver.c`, собранный с `DB=postgres`) автоматически выполняет миграцию схемы (`CREATE TABLE IF NOT EXISTS players`):

| Колонка | Тип PostgreSQL | Назначение |
| :--- | :--- | :--- |
| `player_id` | `SERIAL PRIMARY KEY` | Уникальный внутренний идентификатор рекрута |
| `callsign` | `VARCHAR(32) UNIQUE NOT NULL` | Позывной игрока (ключ поиска при входе) |
| `score_balance` | `INTEGER DEFAULT 1800` | Банковский баланс очков (`1800 pts` на старте) |
| `crew_xp` | `INTEGER DEFAULT 0` | Накопленный боевой опыт экипажа |
| `active_chassis_id` | `SMALLINT DEFAULT 0` | ID выбранной машины (`0` = не выбрана) |
| `mod_slot_0` .. `mod_slot_5` | `SMALLINT DEFAULT 0` | ID установленных модулей в 6 слотах оборудования |
| `vehicle_condition` | `SMALLINT DEFAULT 100` | Прочность корпуса машины (`0..100%`) |
| `crew_med_status` | `SMALLINT DEFAULT 100` | Состояние здоровья экипажа (`0..100%`) |
| `created_at` | `BIGINT DEFAULT 0` | Unix-время регистрации (для 6-часовой форы новичка) |
| `last_logout_ts` | `BIGINT DEFAULT 0` | Unix-время последнего выхода (для расчёта офлайн-ремонта) |

---

## 4. Резервное копирование и диагностика
* **Проверка активных профилей с консоли ВМ:**
  ```bash
  su - postgres -c "psql -d ironcore_db -c 'SELECT player_id, callsign, score_balance, active_chassis_id, vehicle_condition FROM players;'"
  ```
* **Ежедневный дамп БД (cron):**
  ```bash
  mkdir -p /var/backups/ironcore
  su - postgres -c "pg_dump ironcore_db | gzip > /var/backups/ironcore/ironcore_db_\$(date +%F).sql.gz"
  ```
