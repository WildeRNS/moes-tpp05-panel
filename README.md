# MOES TPP05-Z(US) — свій LVGL-дашборд, веб-панель, BT-проксі та Zigbee-координатор

Нативний C-застосунок для настінної панелі **MOES TPP05-Z(US) / CCP-US-AVS**
(Rockchip RK3308B, Linux 5.10 aarch64, 480×854, 239 МБ RAM, без Android).
Повністю замінює стоковий Tuya-UI на власний екран на **LVGL 9.2.2** з живими даними з
Home Assistant (REST API), керується з браузера, використовує вбудовані датчики світла/ToF,
вбудований Bluetooth як **ESPHome BLE proxy**, а радіо EFR32MG21 перепрошито в
**Zigbee-координатор (EmberZNet NCP)**.

> Все перевірено на живій панелі, включно з перезавантаженнями. Працює на «своєму» пристрої,
> нічого не надсилає в хмару Tuya (Tuya-застосунок вимкнений із автозапуску).

| Головний екран | Світла тема | Wi-Fi оверлей | Оверлей інвертора |
|---|---|---|---|
| ![main](docs/dashboard.png) | ![light](docs/dashboard_light.png) | ![wifi](docs/wifi_overlay.png) | ![inv](docs/overlay_inverter.png) |

| Вікно «Світло» (світла тема) | Вікно «Дім» (світла тема) |
|---|---|
| ![light control](docs/light_control.png) | ![house](docs/house_placeholder.png) |

## Що вміє

* **Головний екран**: заряд батареї BMS та інвертор, потужність PV/будинку, генерація за день і
  залишок прогнозу, графік PV за день (історія з `input_text`), тижневий графік, прогноз
  споживання, режим інвертора, статус, попередження. Тема — світла/темна автоматично за
  київським часом (з урахуванням DST) та за освітленістю; ручний перемикач; синхронізація
  часу панелі з HTTP-заголовка `Date:` (у панелі немає RTC).
  Остання авто-тема пишеться в `/tuya/data/ui/theme_state` і береться при старті; поки
  годинник не синхронізовано (панель стартує з 1970 роком), часове правило не діє — тож
  немає чорного кадру при завантаженні вдень і залежності від доступності HA.
  У шапці замість заголовка — **годинник з датою** (Київ, `16:23 • ср, 23`: `HH:MM • <день>, <число>`;
  до синхронізації `--:--`), білий в обох темах; праворуч у шапці — лише Wi-Fi-іконка. Режим
  інвертора (SBU/SUB, зелений/синій) — у середній картці PV дрібним шрифтом 16 px по
  центру під значенням генерації; іконка попередження інвертора — у її нижньому правому куті
  (червона, коли `Running with Warnings`, інакше зелена галочка).
  Блок «Генерація PV»: заголовок, під ним в один рядок «Сьогодні: …» (ліворуч) і «Залишок: …»
  (праворуч), нижче високий графік (224 px) з **динамічною віссю Y** — верхня межа щоразу
  підганяється тісною «круглою» оцінкою (1 / 1.2 / 1.5 / 2 / 2.5 / 3 / 4 / 5 / 6 / 8 × 10ⁿ) під
  максимум видимої історії, тож крива заповнює майже всю висоту; підписи шкали (0.1 / 0.05 / 0)
  і ввесь текст блоку — **білі в обох темах**, включно зі світлою. Унизу екрана — дві
  напівпрозорі кнопки в стилі верхніх карток — **«Світло»** і **«Дім»**.
* **Вікна-оверлеї** (BMS, Електрика, Інвертор, Wi-Fi, Світло, Дім — відкриваються тапом по
  картці/кнопці): оформлення відповідає поточній темі — у світлій темі світлий фон (той самий
  `bg.bin` з `bg_opa_light`), білі картки й чорний текст, у темній — темні картки й білий
  текст (перефарбовується в обидва боки при перемиканні теми). Збільшено вертикальні
  проміжки між рядками.
* **Вікно «Світло»** — керування `light.corridor` через HA REST (`light.turn_on/turn_off/toggle`):
  стан (Увімкнено/Вимкнено), кнопка живлення, слайдер яскравості 0–100 % (`brightness_pct`),
  слайдер тону 2000–6493 K (`color_temp_kelvin`, межі з атрибутів сутності). Стан і позиції
  слайдерів оновлюються з HA при відкритті та кожні 5 с, поки вікно відкрите.
* **Вікно «Дім»** — поки що заглушка: картка та кнопка, яка нічого не робить (під майбутні
  пристрої дому).
* **Скрінсейвер** (вмикається/вимикається у веб-панелі, `screensaver`, типово увімкнено):
  коли екран «спить» (таймаут присутності), замість тьмяного дашборда показується притемнений
  фон (`bg.bin`, непрозорість 150/255 поверх чорного) і великий годинник по центру
  (Inter-SemiBold 128 px). Внизу екрана — **погода** з HA: іконка, температура та опис
  (`weather.home`; сутність `weather.*` вибирається у веб-панелі в блоці «Датчики та екран» —
  світч **«Погода на скрінсейвері»** (`weather_on`) і поле **`weather_entity`** одразу під ним;
  оновлення раз на ~60 с; стани sunny/cloudy/partlycloudy/rainy/pouring/snowy/fog/windy/
  lightning/hail тощо мапляться на український опис та іконку Material Symbols).
  Поки скрінсейвер увімкнено, сон завжди приглушує підсвітку до
  `presence_dim`, а не вимикає її повністю — інакше заставки не було б видно. Пробудження
  (присутність/дотик) повертає дашборд із плавним розворотом яскравості.
* **Плавна яскравість**: усі зміни підсвітки (пробудження за presence/дотиком, автояскравість
  за lux, згасання при засинанні) проходять через 25-мс рампу: ~16% залишкової різниці за тік,
  повний перепад ~0.6–0.9 с — без стрибків; у спокої sysfs не смикається.
* **Фон** (необов'язково): `/tuya/data/ui/bg.bin` — зображення 480×854 RGB565. Непрозорість
  окремо для темної та світлої теми (`bg_opa_dark`, `bg_opa_light`, 0–100 %, у веб-панелі);
  якщо файлу немає, лишається плаский фон.
* **Оверлеї** (тап по картках): BMS, будинок, інвертор, Wi-Fi. Автозакриття 30 с, кнопка «‹».
  Анімація стрілки заряджання, коли інвертор заряджає.
* **Веб-панель на `:8080`** (без авторизації — тільки LAN):
  * сутності HA (41 поле, з підписами; групи «Головний екран», «BMS», «Електрика», «Інвертор») → `POST /save`, `/tuya/data/ui/entities.ini`, застосовується за ~5 с;
  * погода на скрінсейвері: світч `weather_on` (біля `screensaver`) і поле `weather_entity` у формі «Датчики та екран»; сутність зберігається в `entities.ini` (перезапис одного ключа, решта полів /save не зачіпає);
  * датчики й пороги: автояскравість за lux, сон за ToF-присутністю (таймаут, яскравість/вимкнення),
    нічна тема за lux → `POST /settings`, `/tuya/data/ui/settings.ini`;
  * **Wi-Fi**: статус, скан мереж, підключення до нової мережі (див. «Захист Wi-Fi»);
  * **Bluetooth-проксі**: увімк./вимк., назва/зона/порт/ключ шифрування/mDNS/`avoid_wifi` → перезапуск;
  * **Zigbee**: статус моста, підказки, перезапуск моста;
  * `GET /state` — JSON із показників датчиків/екрана (для сенсорів HA через REST).
* **Датчики панелі**: `cg5256-light` (lux) і `vi5300-tof` (відстань) напряму із sysfs IIO:
  автояскравість, сон за відсутністю людини (з пробудженням дотиком без «кліку»), нічна тема.
* **Wi-Fi**: `wpa_supplicant`, `udhcpc`; індикатор у шапці (синій — підключено, сірий — ні) і
  **безпечна** зміна мережі через веб-панель (резервна мережа + автоматичний відкат).
* **Bluetooth**: вбудований Realtek RTL8723FS (`hci0`) як ESPHome-сумісний проксі
  (**btproxy** v0.11.0, BlueZ backend), порт 6053.
* **Zigbee**: EFR32MG21A020F768IM32 прошито як **EmberZNet NCP (EZSP v19)**; UART→TCP міст на
  `:6638` для ZHA (`socket://IP:6638`) або Zigbee2MQTT (`tcp://IP:6638`).

## Структура

```
panel-ui/            C-застосунок LVGL (main.c ~119 КБ), lv_conf.h, Makefile, fonts/
panel/init.d/        S99tuya-app (наш автозапуск), S60dropbear
panel/scripts/       btproxy_ctl.sh, zigbee_bridge.sh  → класти в /tuya/data/bin/
panel/examples/      config.ini.example, settings.ini.example, btproxy.conf.example
firmware/            прошивки радіо (робота автора robolegion.com, див. firmware/README.md)
tools/               poc_8090.py (root через factory-порт), xmodem_flash.py (Gecko Bootloader XMODEM),
                     make_bg.py (PNG → bg.bin 480×854 RGB565)
assets/              bg-source.png (вихідне зображення), bg-480x854.png, bg.bin
docs/                скріншоти
```

## Збірка

```sh
# 1) LVGL 9.2.2
curl -L https://github.com/lvgl/lvgl/archive/refs/tags/v9.2.2.tar.gz -o lvgl.tar.gz
tar xzf lvgl.tar.gz -C panel-ui/          # → panel-ui/lvgl-9.2.2

# 2) крос-компілятор (musl, aarch64)
#    напр. aarch64-linux-musl-cross з https://musl.cc/ (розпакувати, додати bin у PATH або CROSS=...)

cd panel-ui
make -j4 CROSS=/шлях/до/aarch64-linux-musl-cross/bin/aarch64-linux-musl-
# → build/lvgl_hello (статичний aarch64, ~1.2 МБ)
```

`Makefile` параметризовано: `CROSS` (префікс компілятора) і `LVGL_DIR`.
`lv_conf.h`: обов'язково `LV_USE_STDLIB_SPRINTF LV_STDLIB_CLIB` (інакше `%0.1f` не форматиться).

Шрифти з `panel-ui/fonts/` — на панель у `/tuya/data/ui/fonts/`.

## Встановлення на панель

> Спочатку бекап: у `~/.hermes/backups/...` (у нас) або просто зкопіюйте те, що змінюєте.
> Стоковий `/tuya/data/etc/init.d/S99tuya-app` збережіть — це шлях відкату до Tuya-UI.

1. **Root.** У factory-тесті панелі (порт 8090, односесійний; перше з'єднання після ребуту) —
   `python3 tools/poc_8090.py 192.168.5.140` → тимчасовий root-telnet на 2323 (до ребуту).
   Метод із статті автора «Factory Root» (unquoted `fileType`). Далі — ставимо `dropbear`
   (статичний aarch64-musl білд: https://github.com/sagemathinc/dropbear/releases →
   `dropbear-aarch64-linux-musl.tar.xz`): `/tuya/data/bin/dropbear`, `/tuya/data/etc/init.d/S60dropbear`, ключ у
   `/tuya/data/root/.ssh/authorized_keys`, `/tuya/data/etc/passwd` з
   `root:x:0:0:root:/tuya/data/root:/bin/sh`, `chmod 700/600` на `.ssh`.
2. **Файли** (можна по scp / `cat >` через ssh):
   * `/tuya/data/bin/lvgl_hello` (chmod 755), `/tuya/data/bin/btproxy_ctl.sh`, `/tuya/data/bin/zigbee_bridge.sh`
   * `/tuya/data/ui/fonts/*`
   * `/tuya/data/ui/config.ini` (chmod 600) — за `panel/examples/config.ini.example`:
     `ha_url`, `ha_token` (long-lived token HA), `theme_mode=auto|light|dark`
   * за бажанням `/tuya/data/ui/settings.ini`, `/tuya/data/ui/btproxy.conf` (chmod 600)
   * якщо потрібен BT-проксі: `/tuya/data/bin/btproxy` (бінарник btproxy v0.11.0 для linux-arm64,
     ~4.4 МБ — з https://github.com/yuzi-co/btproxy/releases, у репо не входить)
3. **Автозапуск**: `/tuya/data/etc/init.d/S99tuya-app` (chmod 755) з `panel/init.d/`
   (оригінальний збережено як `panel/init.d/S99tuya-app.orig` — він лише запускав `/tuya/app/startup.sh`).
   Він піднімає `wlan0`/`wpa_supplicant`/`udhcpc` з `/tuya/data/wpa_0_8.conf`, стартує
   `btproxy_ctl.sh`, `zigbee_bridge.sh`, наш дашборд і `S60dropbear`; Tuya-UI (`voice_control_rk3308`),
   `cpcd`/`zigbeed`/`socat`-Tuya, `matter.sh` не запускаються.
4. **Ребут.** Через ~40 с — SSH і `http://<ip>:8080`.

Всі файли на панелі:

| Шлях | Призначення |
|---|---|
| `/tuya/data/bin/lvgl_hello` | дашборд (+ веб-сервер :8080) |
| `/tuya/data/bin/btproxy`, `btproxy_ctl.sh` | ESPHome BLE proxy :6053 |
| `/tuya/data/bin/zigbee_bridge.sh`, `/tuya/app/bin/socat` | NCP UART→TCP :6638 |
| `/tuya/data/ui/config.ini` | HA URL/токен, тема (600) |
| `/tuya/data/ui/entities.ini` | перевизначення ID сутностей (600, опційно) |
| `/tuya/data/ui/settings.ini` | пороги датчиків/екрана (600) |
| `/tuya/data/ui/theme_state` | остання авто-тема (`0`/`1`), пише сама панель |
| `/tuya/data/ui/bg.bin` | фон 480×854 RGB565 (необов'язково) |
| `/tuya/data/ui/btproxy.conf` | налаштування BT-проксі (600) |
| `/tuya/data/ui/fonts/` | шрифти |
| `/tuya/data/wpa_0_8.conf` | Wi-Fi (600; `.good`/`.bak` — для відкату) |

## Захист Wi-Fi (щоб не втратити панель)

`POST /wifi` (SSID+пароль):
* перед записом зберігається робочий конфіг `wpa_0_8.conf.good` (якщо зараз є зв'язок);
* нова мережа пишеться з `priority=10`, попередня лишається в конфігу нижчим пріоритетом →
  `wpa_supplicant` сам вертається на неї, якщо нова не асоціюється (у панелі видно «Резервна мережа»);
* якщо через ~60–90 с немає ні `wpa_state=COMPLETED`, ні IP — фоновий watchdog повертає
  `.good`, робить `reconfigure` і перезапускає `udhcpc`.
* Якщо пароль неправильний і для тієї ж мережі — панель повертається сама (перевірено: ~87 с).

Індикатор у шапці: `wifi` синім (`#2196F3`), коли підключено (operstate up + IP), `wifi_off` сірим —
коли ні; тап відкриває оверлей (SSID, IP, шлюз, сигнал/швидкість, MAC). `wpa_cli` без `iw`.

## Фон

`bg.bin` — кадровий буфер 480×854 у RGB565 (little-endian, 819 840 байт). Робиться з будь-якого PNG/JPG:

```sh
python3 tools/make_bg.py assets/bg-source.png assets/bg.bin --darken 0.9 --png preview.png
# --darken — множник яскравості (0.9 для темної теми, щоб білий текст читався)
scp assets/bg.bin root@<ip>:/tuya/data/ui/bg.bin     # 644; застосується після перезапуску lvgl_hello
```

Точний розмір — **480×854** (пропорція 0.562:1); більше можна, скрипт сам кадрує по центру
(cover). `assets/bg-source.png` — оригінал 480×854. У темній темі фон малюється з повною
непрозорістю, у світлій — 44% поверх `#FAFAFA` (за замовчуванням; бірюзові трикутники
видно, чорний текст контрастний). Обидва значення задаються окремо у веб-панелі —
`bg_opa_dark` / `bg_opa_light` (0–100 %, застосовується за ~5 с, без перезапуску). Без `bg.bin`
працює як раніше (плаский фон).

## Датчики й пороги

`settings.ini` (усі — у веб-панелі):
`auto_brightness`, `bright_min`, `bright_max` (0–255), `presence_on`, `presence_action` (0=зменшити
яскравість, 1=вимкнути підсвітку), `presence_dim`, `presence_timeout` (с), `presence_dist` (мм, сирий
ToF: присутній, якщо `0 < dist < presence_dist`), `lux_theme`, `lux_theme_thresh` (lux).
Сира освітленість — `in_illuminance_raw × in_illuminance_scale (0.025)` ([sysfs IIO](https://docs.kernel.org/driver-api/iio/)),
ToF — `in_distance_raw` (scale 1, мм). `bg_opa_dark`, `bg_opa_light` — непрозорість фонового
зображення у % для темної/світлої теми (0 — фон не видно, 100 — повністю; за замовчуванням 100 / 44).
`screensaver` — 1/0: показувати скрінсейвер під час сну.
`weather_on` — 1/0: показувати блок погоди внизу скрінсейвера.
Пробудження по дотику не «продавлює» кнопку
(`lv_indev_wait_release`). `GET /state` → `{"lux":…,"distance_mm":…,"presence":0|1,"brightness":…,"sleeping":…,"dark":…,"theme_mode":…,"ha_fail":…}` —
можна вішати як HA REST-сенсори.

## Bluetooth-проксі (ESPHome)

Вбудований Realtek RTL8723FS вже піднімається `/etc/init.d/S66bluetooth`
(`rtk_hciattach -n -s 115200 /dev/ttyS4 rtk_h5` + `bluetoothd --compat`), тому btproxy працює з BlueZ-backend.
`btproxy_ctl.sh start` читає `btproxy.conf`:
`enabled`, `name`, `area`, `port` (6053), `mdns` (0 — на панелі немає avahi/mDNS, додавайте в HA вручну),
`avoid_wifi` (1 — на 2.4 ГГц виключає BLE-канали, що перетинаються з каналом Wi-Fi),
`enc_key` (порожньо — без шифрування; краще задати ключ; він же — у HA).
Виклик: `btproxy -name … -listen :PORT -mdns=false -update-check=false [-area …] [-avoid-wifi CH] [-encryption-key …]`.
У HA: **Налаштування → Пристрої та служби → Додати інтеграцію → ESPHome** → хост-IP панелі, порт 6053.
Обмеження: BlueZ 5.50 (пасивний скан потребує 5.56+) → активний скан; антена спільна з Wi-Fi.

## Zigbee-координатор (NCP)

Радіо: EFR32MG21A020F768IM32, UART `/dev/ttyS0` 460800 8N1 RTS/CTS. Стоковий стан — Tuya
multiprotocol RCP + `cpcd`/`zigbeed` на Linux; ми вимкнули їх і прошили радіо образом
`firmware/robolegion-sdk2026.6.2/tpp05-zigbee-ncp-sdk2026.6.2.gbl` (EmberZNet 9.1.2, EZSP v19) —
див. `firmware/README.md` (звідки файли, контрольні суми).

**Прошивка** (без ST-LINK — через Gecko Bootloader v1.9.2, UART XMODEM 115200):
```sh
# 1) залити .gbl у /tmp/ncp.gbl на панелі; переконатись, що cpcd/zigbeed/socat не працюють
# 2) запустити на хості (відкриває tty-рідер ПЕРЕД GPIO-скиданням — меню «BL >» друкується один раз):
python3 tools/xmodem_flash.py --host 192.168.5.140 --gbl firmware/robolegion-sdk2026.6.2/tpp05-zigbee-ncp-sdk2026.6.2.gbl
```
GPIO-послідовність — `zigbee_mod` із `/tuya/app/bin` (`hard_reset_init; bootloader_init;
bootloader_enable; hard_reset_recovery 0.1 0.3; bootloader_disable`), драйвер `bootloader_enable`
тримає GPIO0 (bootloader) низьким, GPIO2 — reset. Після `2. run` застосунок стартує; `stty` назад на
460800. Перевірка: надіслати `1a c0 38 bc 7e` на `:6638` → `1a c1 02 0b 0a 52 7e` (RSTACK).

**Міст**: `zigbee_bridge.sh` (у S99) тримає `stty 460800 … crtscts` + `socat TCP-LISTEN:6638,reuseaddr,nodelay,fork /dev/ttyS0`
(`fork` обов'язковий, щоб LISTEN не зникав під час з'єднання).
* **ZHA**: Додати інтеграцію → Zigbee Home Automation → радіо **EZSP** → шлях
  `socket://<ip-панелі>:6638` (потрібні свіжі `bellows`/`zigpy` — EZSP v19).
* **Zigbee2MQTT**: `serial: { adapter: ember, port: tcp://<ip>:6638 }`.
Перше підключення сформує мережу (NVM3 у радіо порожній після RCP); далі — як звичайний координатор.
Стоковий відкат: `firmware/stock/stock-tuya-rcp-gsdk4.2.3.gbl` через той самий bootloader;
повний дамп `efr32mg21-flash.bin` — для SWD (ST-LINK).

## Відкат/бекапи

* Збережіть стокові `/tuya/data/etc/init.d/S99tuya-app` (копія — `panel/init.d/S99tuya-app.orig`) та `/tuya/data/wpa_0_8.conf`.
* Стоковий RCP і повний flash-дамп радіо — `firmware/stock/`.
* Файли, які ми змінюємо в системі: `/tuya/data/**` (rootFS-розділ), `/tuya/data/etc/passwd`.
* Тута-даних/хмари застосунок не використовує (немає `cpcd/zigbeed/voice_control`).

## Ліцензії та подяки

* Код у цьому репо — MIT (`LICENSE`). Шрифти — OFL/Apache (`panel-ui/fonts/`), LVGL — MIT.
* **Прошивки радіо у `firmware/` — не наші**: зібрані та опубліковані Konstantin Severov
  ([robolegion.com](https://robolegion.com/moes-smart-panel-taming-the-zigbee-radio/), листопад 2026,
  Simplicity SDK 2026.6.2). Покладені сюди, бо Яндекс.Диск заблоковано в Україні; авторство за автором,
  при бажанні автора — приберемо. `firmware/stock/efr32mg21-flash.bin` — його дамп стокового радіо.
* btproxy — https://github.com/yuzi-co/btproxy; dropbear — https://github.com/sagemathinc/dropbear;
  ідея й дослідження панелі — robolegion.com (серія «MOES Smart Panel»).
* Проєкт не пов'язаний із Tuya, MOES, Silicon Labs. Використовуйте на свій ризик.
