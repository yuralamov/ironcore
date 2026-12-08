# Развертывание тестовой продакшен-инфраструктуры IronCore

Документ описывает топологию локального тестового стенда, настройку виртуальных машин на базе **Debian 13 (Trixie) netinst**, конфигурацию СУБД **PostgreSQL**, балансирующего/криптографического шлюза **Nginx** (HTTPS CDN + UDP Stream Proxy) и связку с игровым сервером на **Raspberry Pi 4**.

---

## 1. Сетевая топология стенда (`192.168.0.0/24`)

| Узел | ОС / Железо | Ресурсы | IP-адрес | Роль в архитектуре IronCore |
| :--- | :--- | :--- | :--- | :--- |
| **Game Server** | Raspberry Pi 4 (Debian ARM64) | 4 core / 4 GB | `192.168.0.150/24` | Авторитативный игровой сервер `ironcore_server` (ENet UDP `:7777`, тикрейт 30 Hz). |
| **DB Node** | VM Debian 13 netinst | 2 core / 2 GB RAM / 32 GB | `192.168.0.129/24` | Персистентная СУБД **PostgreSQL** (профили игроков, экономика, техника, экипажи, логи боев). |
| **Edge / CDN Proxy** | VM Debian 13 netinst | 2 core / 2 GB RAM / 32 GB | `192.168.0.130/24` | Шлюз **Nginx**: HTTPS (TLS 1.3) раздача карт (`*.icmap`) и 3D-моделей (`*.glb`), авторизация, UDP-проксирование на `.150:7777`. |
| **Game Client** | Workstation (Ubuntu 26.04) | Desktop GPU | `192.168.0.200/24` | Игровой клиент `ironcore_client` (2D/3D Raylib) + редактор карт `ironcore_editor`. |

---
`/etc/hosts` на ironcore-db, ironcore-prx, ironcore

```
127.0.0.1	localhost
192.168.0.129	ironcore-db.WORKGROUP	ironcore-db
192.168.0.130	ironcore-prx.WORKGROUP	ironcore-prx
192.168.0.150	ironcore.WORKGROUP		ironcore
```

## 2. Настройка ВМ №1: Сервер базы данных PostgreSQL (`192.168.0.129`)

### 2.1 Установка пакетов
```bash
sudo apt update && sudo apt upgrade -y
sudo apt install -y postgresql postgresql-client ufw
```

### 2.2 Создание базы данных и пользователя `ironcore`
```bash
sudo -u postgres psql << 'EOF'
CREATE USER ironcore WITH PASSWORD 'ironcore_secret_pass';
CREATE DATABASE ironcore_db OWNER ironcore ENCODING 'UTF8';
GRANT ALL PRIVILEGES ON DATABASE ironcore_db TO ironcore;
EOF
```

### 2.3 Разрешение подключений от игрового сервера (`192.168.0.150`)
1. В файле `/etc/postgresql/17/main/postgresql.conf` (версия каталога может быть `16` или `17`):
   ```ini
   listen_addresses = '127.0.0.1,192.168.0.129'
   ```
2. В конец файла `/etc/postgresql/17/main/pg_hba.conf` добавьте правило доступа только с Raspberry Pi:
   ```text
   host    ironcore_db     ironcore        192.168.0.150/32        scram-sha-256
   ```
3. Перезапустите PostgreSQL и настройте фаервол:
   ```bash
   sudo systemctl restart postgresql
   sudo ufw allow from 192.168.0.150 to any port 5432 proto tcp
   sudo ufw allow ssh
   sudo ufw enable
   ```

---

## 3. Настройка ВМ №2: Шлюз Nginx, HTTPS CDN и UDP-прокси (`192.168.0.130`)

### 3.1 Установка Nginx с модулем `stream` (для UDP ENet) и OpenSSL
```bash
sudo apt update && sudo apt upgrade -y
sudo apt install -y nginx libnginx-mod-stream openssl ufw
```

### 3.2 Генерация самоподписанного TLS-сертификата для тестового стенда
```bash
sudo mkdir -p /etc/nginx/ssl
sudo openssl req -x509 -nodes -days 3650 -newkey rsa:2048 \
  -keyout /etc/nginx/ssl/ironcore.key \
  -out /etc/nginx/ssl/ironcore.crt \
  -subj "/C=RU/ST=SPb/L=StPetersburg/O=IronCore/CN=192.168.0.130"
```

### 3.3 Подготовка каталогов раздачи ассетов (карты `.icmap`, 3D-модели `.glb`, конфиги)
```bash
sudo mkdir -p /var/www/ironcore_assets/{maps,models,textures}
sudo chown -R www-data:www-data /var/www/ironcore_assets
```

### 3.4 Конфигурация Nginx (HTTPS CDN + UDP-прокси на Raspberry Pi `192.168.0.150:7777`)
Создайте конфиг `/etc/nginx/sites-available/ironcore_cdn`:
```nginx
server {
    listen 443 ssl http2;
    server_name 192.168.0.130;

    ssl_certificate     /etc/nginx/ssl/ironcore.crt;
    ssl_certificate_key /etc/nginx/ssl/ironcore.key;
    ssl_protocols       TLSv1.3;

    # Раздача карт (*.icmap), 3D-моделей (*.glb) и патчей клиентам
    location /assets/ {
        alias /var/www/ironcore_assets/;
        autoindex on;
        add_header Cache-Control "public, max-age=3600";
    }
}
```
Активируйте сайт:
```bash
sudo ln -sf /etc/nginx/sites-available/ironcore_cdn /etc/nginx/sites-enabled/
```

Добавьте блок `stream` в конец `/etc/nginx/nginx.conf` для прозрачного UDP-проксирования игрового трафика ENet (`:7777`) от клиентов (`192.168.0.200`) к серверу на Raspberry Pi (`192.168.0.150`):
```nginx
stream {
    upstream ironcore_game_udp {
        server 192.168.0.150:7777;
    }

    server {
        listen 7777 udp reuseport;
        proxy_pass ironcore_game_udp;
        proxy_responses 1;
        proxy_timeout 30s;
    }
}
```

Проверьте конфигурацию, перезапустите Nginx и откройте порты:
```bash
sudo nginx -t && sudo systemctl restart nginx
sudo ufw allow 443/tcp
sudo ufw allow 7777/udp
sudo ufw allow ssh
sudo ufw enable
```

---

## 4. Подготовка сборочного окружения на Raspberry Pi (`192.168.0.150`) для PostgreSQL

Перед переводом `server/db_driver.c` на PostgreSQL установите клиентскую библиотеку `libpq-dev` на Raspberry Pi:
```bash
sudo apt update
sudo apt install -y libpq-dev
```
