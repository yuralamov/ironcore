# 11. Узел шлюза Nginx, UDP-прокси и CDN ассетов (`ironcore-prx`, `192.168.0.130`)

Документ описывает настройку пограничного сервера **Nginx** на базе **Debian 13 (Trixie) netinst** (`2 core / 2 GB RAM / 32 GB SSD`, IP `192.168.0.130/24`), правила прозрачного проксирования игрового трафика ENet и **точную структуру каталогов для раздачи карт, 3D-моделей, текстур и звуков клиентам**.

---

## 1. Установка Nginx и генерация TLS-сертификата
Выполняется на ВМ `192.168.0.130` под `root`:
```bash
apt update && apt upgrade -y
apt install -y nginx libnginx-mod-stream openssl ufw

mkdir -p /etc/nginx/ssl
openssl req -x509 -nodes -days 3650 -newkey rsa:2048 \
  -keyout /etc/nginx/ssl/ironcore.key \
  -out /etc/nginx/ssl/ironcore.crt \
  -subj "/C=RU/ST=SPb/L=StPetersburg/O=IronCore/CN=192.168.0.130"
```

---

## 2. Точная структура каталогов CDN (`/var/www/ironcore_assets/`)

Все игровые файлы, которые клиенты загружают по HTTPS (`https://192.168.0.130`), раскладываются строго по следующей иерархии, зеркалирующей структуру `IronCore/assets/`:

```text
/var/www/ironcore_assets/                   # Корень раздачи (URL: https://192.168.0)
├── manifest.json                           # Индекс версий и контрольных сумм SHA-256 всех пакетов
├── specs/                                  # Единые справочники контракта v2.0
│   └── env_objects.json                    # Паспорта объектов окружения (из IronCore/assets/specs/)
├── maps/                                   # Скомпилированные локации из ironcore_editor_ds
│   └── <map_name>/                         # Например: /var/www/ironcore_assets/maps/Edenbridge/
│       ├── map.icmap                       # Паспорт, тактика, препятствия, высоты (format_version=2)
│       ├── surface_mask.bin                # Бинарная маска покрытий 1..9 (16b header ICSM)
│       ├── splat_map.png                   # RGBA8888 маска весов материалов (1024x1024)
│       ├── tactical_2d.png                 # Штабной планшет с изогипсами (2048x2048)
│       └── env_objects.json                # (Опционально) Локальные переопределения карты
├── vehicles/                               # Пакеты бронетехники из ironcore_vehicle_studio
│   └── <vehicle_id>/                       # Например: /var/www/ironcore_assets/vehicles/t34_85/
│       ├── vehicle.icveh                   # Паспорт машины, бронирования, слотов и Empty-узлов
│       ├── model.glb                       # 3D-модель (glTF 2.0)
│       ├── textures/                       # PBR-карты (albedo.png, normal.png, roughness.png, metallic.png, ao.png)
│       └── sights/
│           └── gunner_reticle.png          # Прицельная сетка наводчика
├── models/                                 # Статические 3D-модели окружения и съёмных модулей (Blender)
│   ├── env/                                # Здания, деревья, валуны, заборы, руины
│   │   ├── brick_house_lod0.glb
│   │   ├── brick_house_lod1.glb
│   │   ├── brick_house_ruins.glb
│   │   ├── pine_tree_thick_lod0.glb
│   │   ├── pine_tree_thick_lod1.glb
│   │   ├── pine_tree_fallen.glb
│   │   └── wood_fence_lod0.glb
│   └── modules/                            # Съёмные 3D-модули для креплений mod_mount_0..5
│       ├── mod_ir_searchlight.glb
│       └── mod_dozer_blade.glb
├── textures/                               # Общие тайловые PBR-материалы и панорамы неба
│   ├── sky/                                # Панорамы скайбокса (equirectangular, без мипмапов)
│   │   └── kloofendal_48d.png
│   ├── terrain_grass/                      # Комплект травы (albedo.png, normal.png, roughness.png, ao.png)
│   ├── terrain_dirt/                       # Комплект грунта/пашни
│   └── terrain_asphalt/                    # Комплект асфальта/бетона
└── sounds/                                 # Звуковые банки из ironcore_sound_studio
    ├── sound_bank.icsnd                    # Манифест звуковых событий (format_version=2)
    ├── engines/
    ├── tracks/
    ├── weapons/
    ├── impacts/
    └── crew_voice/
```

### 2.1 Создание каталогов и прав доступа на `192.168.0.130`
```bash
mkdir -p /var/www/ironcore_assets/{specs,maps,vehicles,models/env,models/modules,textures/sky,sounds}
chown -R www-data:www-data /var/www/ironcore_assets
chmod -R 755 /var/www/ironcore_assets
```

### 2.2 Команды публикации нового контента с рабочей станции (`192.168.0.200`)
```bash
# Публикация новой карты из редактора на CDN и игровой сервер:
rsync -avz --delete ~/ironcore/assets/maps/Edenbridge/ root@192.168.0.130:/var/www/ironcore_assets/maps/Edenbridge/
rsync -avz --delete ~/ironcore/assets/maps/Edenbridge/ yura@192.168.0.150:~/ironcore/assets/maps/Edenbridge/

# Публикация общего справочника паспортов окружения:
scp ~/ironcore/assets/specs/env_objects.json root@192.168.0.130:/var/www/ironcore_assets/specs/
scp ~/ironcore/assets/specs/env_objects.json yura@192.168.0.150:~/ironcore/assets/specs/
```

---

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
