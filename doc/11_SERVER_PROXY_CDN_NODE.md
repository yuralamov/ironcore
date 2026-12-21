# 11. Узел шлюза Nginx, UDP-прокси и CDN ассетов (`ironcore-prx`, `192.168.0.130`)

Шлюз на Debian 13 (`192.168.0.130/24`) проксирует игровой UDP-трафик ENet (`:7777`) на `192.168.0.150:7777` и отдаёт содержимое `ironcore_data/ironcore_assets/` по HTTPS (`:443`, префикс `/assets/`).

## 1. Структура каталогов `/var/www/ironcore_assets/`
Дерево зеркалирует `ironcore_data/ironcore_assets/` (каталог `_archive/` и `.gitkeep` на CDN не выгружаются):
```text
/var/www/ironcore_assets/
├── icons/
├── manifest.json
├── maps/<map_name>/
│   ├── map.icmap
│   ├── surface_mask.bin
│   ├── splat_map.png
│   ├── tactical_2d.png
│   └── env_objects.json              # (Опционально) локальные переопределения карты
├── models/
│   ├── env/
│   └── modules/
├── sounds/
│   ├── sound_bank.icsnd
│   ├── crew_voice/
│   ├── engines/
│   ├── impacts/
│   ├── tracks/
│   └── weapons/
├── specs/
│   └── env_objects.json
├── textures/
│   ├── sky/<sky_name>/panorama.png   # Фиксированное имя файла внутри папки неба
│   └── <textures_group>/<textures_name>/
└── vehicles/<vehicle_name>/
    ├── vehicle.icveh
    ├── model.glb
    ├── textures/
    └── sights/gunner_reticle.png
```

## 2. Публикация с рабочей станции (`192.168.0.200`)
На RPi (`192.168.0.150`) файлы синхронизируются через `git pull` и автодокачку с CDN, поэтому `rsync` запускается только на `ironcore-prx`:
```bash
rsync -avz --delete \
  --exclude='_archive/' \
  --exclude='.gitkeep' \
  ../ironcore_data/ironcore_assets/ \
  yura@192.168.0.130:/var/www/ironcore_assets/
```


## 3. Конфигурация Nginx (HTTPS CDN + Двусторонний UDP-прокси)

### 3.1 Сайт раздачи ассетов (`/etc/nginx/sites-available/ironcore_cdn`)
```nginx
server {
    listen 443 ssl http2;
    server_name 192.168.0.130;

    ssl_certificate     /etc/nginx/ssl/ironcore.crt;
    ssl_certificate_key /etc/nginx/ssl/ironcore.key;
    ssl_protocols       TLSv1.3;

    # Ограничение максимального размера отдачи одного файла (бандл карты/модели)
    client_max_body_size 100M;

    location /assets/ {
        alias /var/www/ironcore_assets/;
        autoindex on;
        autoindex_exact_size off;
        autoindex_localtime on;

        # Кэширование статических моделей, текстур и звуков
        add_header Cache-Control "public, max-age=3600";
        add_header Access-Control-Allow-Origin "*";
    }
}
```
Активируйте конфигурацию:
```bash
ln -sf /etc/nginx/sites-available/ironcore_cdn /etc/nginx/sites-enabled/ironcore_cdn
rm -f /etc/nginx/sites-enabled/default
```

### 3.2 Прозрачный UDP-прокси игрового трафика ENet (`/etc/nginx/nginx.conf`)
Добавьте блок `stream` в конец `/etc/nginx/nginx.conf`:
```nginx
stream {
    upstream ironcore_game_udp {
        server 192.168.0.150:7777;
    }

    server {
        listen 7777 udp reuseport;
        proxy_pass ironcore_game_udp;
        # ВАЖНО: не указывать proxy_responses 1; — ENet требует постоянную двустороннюю UDP-сессию!
        proxy_timeout 60s;
    }
}
```

### 3.3 Проверка, перезапуск и фаервол (`ufw`)
```bash
nginx -t && systemctl restart nginx
ufw allow 443/tcp
ufw allow 7777/udp
ufw allow ssh
ufw enable
```
