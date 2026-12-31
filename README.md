# MOES TPP05-Z(US) — LVGL-дашборд, голосовий асистент, веб-панель, BT-проксі та Zigbee-координатор

Нативний C-застосунок для настінної панелі **MOES TPP05-Z(US) / CCP-US-AVS**
(Rockchip RK3308B, Linux 5.10 aarch64, 480×854, 239 МБ RAM, без Android).
Повністю замінює стоковий Tuya-UI на власний екран на **LVGL 9.2.2** з живими даними з
Home Assistant (REST API), керується з браузера, використовує вбудовані датчики світла/ToF,
вбудований Bluetooth як **ESPHome BLE proxy**, а радіо EFR32MG21 перепрошито в
**Zigbee-координатор (EmberZNet NCP)**. Також це **локальний голосовий асистент**
(«Алекса» → Home Assistant Assist → TTS) і **кастомна інтеграція `tpp05_panel` для Home Assistant**.

> Все перевірено на живій панелі, включно з перезавантаженнями. Працює на «своєму» пристрої,
> нічого не надсилає в хмару Tuya (Tuya-застосунок вимкнений із автозапуску).

<!-- ha-marketplace:exclude-start -->
[![Open your Home Assistant instance and open a repository in the Marketplace.](https://my.home-assistant.io/badges/hacs_repository.svg)](https://my.home-assistant.io/redirect/hacs_repository/?owner=WildeRNS&repository=moes-tpp05-panel&category=integration)

**Встановлення з Marketplace або HACS** — кнопка вище відкриває репозиторій у вашому Home Assistant.
<!-- ha-marketplace:exclude-end -->

| Головний екран · темна | Дім · темна | Світло · темна |
|---|---|---|
| ![main dark](docs/dashboard.png) | ![house dark](docs/house_dark.png) | ![light dark](docs/light_dark.png) |

| Головний екран · світла | Дім · світла | Світло · світла |
|---|---|---|
| ![main light](docs/dashboard_light.png) | ![house light](docs/house_light.png) | ![light light](docs/light_light.png) |

| Світло · прокрутка · темна | Світло · прокрутка · світла |
|---|---|
| ![light scroll dark](docs/light_scroll_dark.png) | ![light scroll light](docs/light_scroll_light.png) |

| Світло · нові кімнати · темна | Світло · нові кімнати · світла |
|---|---|
| ![light rooms dark](docs/light_rooms_dark.png) | ![light rooms light](docs/light_rooms_light.png) |

| Штори · темна | Штори · світла |
|---|---|
| ![curtain dark](docs/curtain_dark.png) | ![curtain light](docs/curtain_light.png) |

| BMS · темна | Електрика · темна | Інвертор · темна |
|---|---|---|
| ![bms dark](docs/overlay_bms_dark.png) | ![electric dark](docs/overlay_electric_dark.png) | ![inverter dark](docs/overlay_inverter.png) |

| BMS · світла | Електрика · світла | Інвертор · світла |
|---|---|---|
| ![bms light](docs/overlay_bms_light.png) | ![electric light](docs/overlay_electric_light.png) | ![inverter light](docs/overlay_inverter_light.png) |

| Wi-Fi · темна | Wi-Fi · світла |
|---|---|
| ![wifi dark](docs/wifi_overlay.png) | ![wifi light](docs/wifi_light.png) |

| Скрінсейвер | Асистент: слухає | Асистент: розпізнає | Асистент: відповідає | Асистент: помилка |
|---|---|---|---|---|
| ![screensaver](docs/screensaver.png) | ![assistant listening](docs/assistant_listening.png) | ![assistant thinking](docs/assistant_thinking.png) | ![assistant answer](docs/assistant_answer.png) | ![assistant error](docs/assistant_error.png) |

Веб-панель `:8080` (скріншоти всіх 5 вкладок): [Огляд](docs/web_overview.png) ·
[Екран і датчики](docs/web_display.png) · [Асистент](docs/web_assistant.png) ·
[Дім](docs/web_home.png) · [Світло](docs/web_lights.png).

## З нуля: стокова панель → наш LVGL (покроково)

Цей розділ — для панелі, яка ще працює на **стоковій прошивці Tuya** (Tuya-UI). Він описує
весь шлях: від першого підключення до Wi-Fi до власного дашборда LVGL і веб-панелі `:8080`.
Нічого з описаного не вимагає паяльника, SWD чи перепрошивки радіо EFR32MG21 — радіо можна
лишити стоковим (BT-проксі та Zigbee-координатор — окремі необов'язкові кроки нижче).

> У прикладах нижче `<panel-ip>` — IP панелі, `<pc-ip>` — IP комп'ютера в тій самій мережі,
> `<ha-ip>` — IP Home Assistant. Замініть їх своїми. Не публікуйте `config.ini`, токени,
> `authorized_keys`, а також SSID/MAC/IP у скріншотах і логах.

### 1. Підключити панель до мережі й дізнатися IP

1. Увімкніть панель зі стоковою прошивкою. Пройдіть стоковий візард Wi-Fi (мережа **2.4 ГГц**;
   RTL8723FS не працює з 5 ГГц) або прив'яжіть панель у Tuya/Smart Life так, як зазвичай, щоб
   вона отримала адресу в вашій LAN. Після отримання IP хмара Tuya для подальших кроків не потрібна.
2. Знайдіть IP панелі у списку DHCP-клієнтів роутера (бажано закріпити її як статичну резервацію,
   щоб IP не змінювався). Перевірте з ПК: `ping -c 3 <panel-ip>`.
3. **Не перевіряйте порт 8090** браузером, `nc` чи сканером до запуску `poc_8090.py`: factory-сервіс
   на стоковій прошивці розрахований на **перше з'єднання після перезавантаження**.

### 2. Тимчасовий root через factory-порт 8090

На ПК має бути Python 3 і цей репозиторій. Скрипт `tools/poc_8090.py` використовує вразливість
factory-тесту (unquoted `fileType`) і піднімає на панелі тимчасовий root-`telnetd` на порту **2323**
(працює до наступного перезавантаження).

1. Вимкніть і знову увімкніть панель (перезавантаження). Дочекайтеся, поки вона знову з'явиться в
   Wi-Fi і почне відповідати на `ping <panel-ip>` (зазвичай ~30–60 с).
2. Відразу запустіть з ПК у теці репозиторію:

   ```sh
   python3 tools/poc_8090.py <panel-ip>
   ```

   Скрипт має вивести `enter_prod:`, `gdl_start:`, `gdl_doing:`, `gdl_finish:` і рядок
   `Temporary root shell: telnet <panel-ip> 2323`. Він мусить бути **першим** з'єднанням на TCP 8090
   після цього ребуту. Якщо сталася помилка/таймаут/відмова — знову перезавантажте панель і
   повторіть; не запускайте скрипт удруге без ребуту.
3. Підключіться до тимчасового root-шелла з ПК:

   ```sh
   telnet <panel-ip> 2323
   # або, якщо немає telnet: nc <panel-ip> 2323
   ```

   Перевірте `id` — має бути `uid=0(root)`. Пароля немає. Шелл живе до перезавантаження панелі,
   тому не закривайте його передчасно й не залишайте порт 2323 доступним із зовнішньої мережі.

### 3. Бекап стокових файлів (обов'язково)

У тимчасовому shell на панелі:

```sh
mkdir -p /tuya/data/stock-backup
cp /etc/init.d/S99tuya-app /tuya/data/stock-backup/S99tuya-app.stock
cp /tuya/data/wpa_0_8.conf /tuya/data/stock-backup/wpa_0_8.conf.stock
cp /etc/passwd /tuya/data/stock-backup/passwd.stock
cp /etc/asound.conf /tuya/data/stock-backup/asound.conf.stock 2>/dev/null
sync
ls -l /tuya/data/stock-backup
```

`/tuya/data` — розділ, який зберігається між перезавантаженнями. Саме `S99tuya-app.stock` —
головний шлях відкату до стокового Tuya-UI. Копія стокового `S99tuya-app` також лежить у репозиторії:
`panel/init.d/S99tuya-app.orig`.

### 4. Постійний SSH: ставимо dropbear

Тимчасовий telnet зникне після ребуту, тому одразу ставимо постійний SSH.

1. **На ПК** підготуйте робочу теку `~/tpp05-bootstrap`:
   - завантажте зі сторінки https://github.com/sagemathinc/dropbear/releases файл
     `dropbear-aarch64-linux-musl.tar.xz` і розпакуйте його;
   - покладіть у `~/tpp05-bootstrap` бінарники `dropbear` (за наявності — також `dropbearkey`);
   - скопіюйте туди ж `panel/init.d/S60dropbear` з цього репозиторію;
   - запустіть простий HTTP-сервер для передачі файлів на панель:

     ```sh
     cd ~/tpp05-bootstrap
     python3 -m http.server 8000 --bind 0.0.0.0
     ```

     Якщо на ПК увімкнений фаєрвол — тимчасово відкрийте TCP 8000 для `<panel-ip>`.

2. **У telnet на панелі** завантажте та встановіть dropbear (перевірте, що `wget` на панелі є):

   ```sh
   mkdir -p /tuya/data/bin /etc/dropbear
   cd /tuya/data/bin
   wget -qO dropbear http://<pc-ip>:8000/dropbear
   chmod 755 dropbear
   # якщо у вас є dropbearkey:
   wget -qO dropbearkey http://<pc-ip>:8000/dropbearkey && chmod 755 dropbearkey
   ```

3. **На ПК** створіть SSH-ключ (якщо його ще немає) і покажіть публічну частину:

   ```sh
   ssh-keygen -t ed25519 -f ~/.ssh/moes_panel_ed25519 -C panel-key
   cat ~/.ssh/moes_panel_ed25519.pub
   ```

   Якщо ключ уже існує — не перезаписуйте його, використайте наявний.

4. **У telnet на панелі** додайте публічний ключ і root-запис у passwd (рядок `ssh-ed25519 ...`
   вставте повністю, одним рядком):

   ```sh
   mkdir -p /tuya/data/root/.ssh
   chmod 700 /tuya/data/root/.ssh
   cat >> /tuya/data/root/.ssh/authorized_keys <<'EOF'
   ssh-ed25519 <ВСТАВТЕ_ПУБЛІЧНИЙ_КЛЮЧ> panel-key
   EOF
   chmod 600 /tuya/data/root/.ssh/authorized_keys
   grep -q '^root:' /etc/passwd || echo 'root:x:0:0:root:/tuya/data/root:/bin/sh' >> /etc/passwd
   mkdir -p /etc/dropbear
   wget -qO /etc/init.d/S60dropbear http://<pc-ip>:8000/S60dropbear
   chmod 755 /etc/init.d/S60dropbear
   /etc/init.d/S60dropbear start
   ```

   `/etc` на панелі — це overlay поверх `/tuya/data/etc`, тому зміни в `/etc/...` зберігаються
   між перезавантаженнями. `S60dropbear` слухає порт 22, парольний вхід вимкнено (`-s`),
   вхід — лише за ключем.

5. **На ПК** перевірте SSH (перший раз підтвердіть fingerprint):

   ```sh
   ssh -i ~/.ssh/moes_panel_ed25519 root@<panel-ip> 'id; uname -a'
   ```

   Має бути `uid=0(root)` і `Linux ... aarch64`. **Не перезавантажуйте панель до встановлення
   нового `S99tuya-app`** (крок 6): стоковий `S99` не запускає `S60dropbear`, і після ребуту SSH
   не підніметься — довелося б знову проходити factory root. Якщо все ж перезавантажили —
   повторіть кроки 2–4.

### 5. Скопіювати дашборд, шрифти й конфіги

Далі працюємо з ПК через `ssh`/`scp` (ключ `~/.ssh/moes_panel_ed25519`). Перед цим переконайтеся,
що у вас є зібраний `build/lvgl_hello` (див. розділ «Збірка» нижче) і стокові файли з кроку 3.

1. **Бінарник, скрипти й шрифти:**

   ```sh
   scp -i ~/.ssh/moes_panel_ed25519 build/lvgl_hello root@<panel-ip>:/tuya/data/bin/
   scp -i ~/.ssh/moes_panel_ed25519 panel/scripts/btproxy_ctl.sh panel/scripts/zigbee_bridge.sh \
       root@<panel-ip>:/tuya/data/bin/
   ssh -i ~/.ssh/moes_panel_ed25519 root@<panel-ip> \
       'chmod 755 /tuya/data/bin/lvgl_hello /tuya/data/bin/btproxy_ctl.sh /tuya/data/bin/zigbee_bridge.sh; mkdir -p /tuya/data/ui/fonts'
   scp -i ~/.ssh/moes_panel_ed25519 panel-ui/fonts/Inter-Medium.ttf panel-ui/fonts/Inter-SemiBold.ttf \
       root@<panel-ip>:/tuya/data/ui/fonts/
   scp -i ~/.ssh/moes_panel_ed25519 panel-ui/fonts/MaterialSymbolsOutlined-subset.ttf \
       root@<panel-ip>:/tuya/data/ui/fonts/MaterialSymbolsOutlined.ttf
   ```

   Важливо: у `/tuya/data/ui/fonts/` файл має називатися саме **`MaterialSymbolsOutlined.ttf`**
   (у репозиторії він `MaterialSymbolsOutlined-subset.ttf`).

2. **Обов'язковий `config.ini`** — підключення до Home Assistant. Зробіть локальну копію
   (не комітьте її!), відредагуйте й залийте з правами `600`:

   ```sh
   cp panel/examples/config.ini.example /tmp/tpp05-config.ini
   $EDITOR /tmp/tpp05-config.ini
   ```

   Мінімум для роботи:

   ```ini
   ha_url=http://<ha-ip>:8123
   ha_token=<ДОВГОТРИВАЛИЙ_ТОКЕН_HA>
   theme_mode=auto
   ```

   `ha_token` — long-lived access token із Home Assistant (Профіль → Безпека → Довготривалі токени
   доступу). `theme_mode` — `auto`, `light` або `dark`. Опційно `wake_host`/`wake_port` — лише
   якщо використовуєте зовнішній TCP wake-сервіс; локальний wake word у бінарнику працює без них.

   ```sh
   scp -i ~/.ssh/moes_panel_ed25519 /tmp/tpp05-config.ini root@<panel-ip>:/tuya/data/ui/config.ini
   ssh -i ~/.ssh/moes_panel_ed25519 root@<panel-ip> 'chmod 600 /tuya/data/ui/config.ini'
   ```

3. **Необов'язкові файли:**
   - `settings.ini` — можна почати з `panel/examples/settings.ini.example` і покласти в
     `/tuya/data/ui/settings.ini` (`chmod 600`). Якщо файлу немає, застосунок використає вбудовані
     типові значення, а при збереженні у веб-панелі створить файл сам.
   - `entities.ini` — перевизначення ID сутностей HA. У репозиторій не входить (ID у кожної
     інсталяції свої); зручніше задати їх після першого запуску у веб-панелі (вкладки «Дім» і
     «Світло»), файл створиться автоматично з правами `600`. Якщо у вас інші назви сутностей,
     ніж типові в коді, обов'язково налаштуйте їх до використання дашборда.
   - `bg.bin` — необов'язковий фон 480×854 RGB565: можна скопіювати `assets/bg.bin` у
     `/tuya/data/ui/bg.bin` або згенерувати зі свого зображення:
     `python3 tools/make_bg.py background.png /tmp/bg.bin --darken 0.82` (потрібен Pillow).
   - **Голосовий асистент** використовує стокові `arecord`, `gst-play-1.0`/`aplay` і
     `/etc/asound.conf` (`pcm.test_mic1`); бінарник уже містить локальний wake word «Алекса».
     Перевірити: `ssh ... 'which arecord gst-play-1.0; grep test_mic1 /etc/asound.conf'`.
     Для відповідей HA потрібен той самий `ha_token`; pipeline вибирається пізніше в HA/веб-панелі.
   - **BT-проксі** (необов'язково, для LVGL не потрібен): окремо завантажте `btproxy` v0.11.0
     для linux-arm64 з https://github.com/yuzi-co/btproxy/releases, покладіть
     `/tuya/data/bin/btproxy` (`chmod 755`), скопіюйте `panel/examples/btproxy.conf.example` у
     `/tuya/data/ui/btproxy.conf` (`chmod 600`) і за потреби відредагуйте. `S99tuya-app` сам
     запустить `btproxy_ctl.sh`, якщо бінарник і конфіг на місці; у HA додається ESPHome BLE proxy
     на `<panel-ip>:6053`.
   - **Zigbee-координатор** (необов'язково, лише після перепрошивки радіо): стокове радіо
     EFR32MG21 — Tuya multiprotocol RCP, для ZHA/Z2M його треба перепрошити в EmberZNet NCP
     (див. `firmware/README.md` і `tools/xmodem_flash.py`). Без перепрошивки `zigbee_bridge.sh`
     не потрібен; не чіпайте радіо, якщо вам потрібен лише LVGL-дашборд.

### 6. Замінити автозапуск і перезавантажити

Стоковий `/etc/init.d/S99tuya-app` запускає `/tuya/app/startup.sh` (Tuya-UI та сервіси). Наш
`S99tuya-app` натомість піднімає `wlan0`/`wpa_supplicant`/`udhcpc` зі стоковим
`/tuya/data/wpa_0_8.conf`, запускає `btproxy_ctl.sh` (якщо є), `zigbee_bridge.sh` (якщо є),
`lvgl_hello` і `S60dropbear`; Tuya-застосунок більше не стартує.

```sh
scp -i ~/.ssh/moes_panel_ed25519 panel/init.d/S99tuya-app root@<panel-ip>:/etc/init.d/S99tuya-app
ssh -i ~/.ssh/moes_panel_ed25519 root@<panel-ip> \
    'chmod 755 /etc/init.d/S99tuya-app /etc/init.d/S60dropbear; sh -n /etc/init.d/S99tuya-app && echo syntax-ok'
```

Після `syntax-ok` перезавантажте панель:

```sh
ssh -i ~/.ssh/moes_panel_ed25519 root@<panel-ip> 'sync; reboot'
```

Зачекайте ~40–60 с. Перевірка:

```sh
ping -c 3 <panel-ip>
ssh -i ~/.ssh/moes_panel_ed25519 root@<panel-ip> \
    'pgrep -lf lvgl_hello; tail -n 20 /tuya/data/lvgl_hello.log; pgrep -f voice_control_rk3308 || true'
curl -s http://<panel-ip>:8080/state
```

`pgrep -lf lvgl_hello` має показати процес, `voice_control_rk3308` — нічого (Tuya-UI не запущена),
а у браузері відкривається `http://<panel-ip>:8080/`. Якщо екран чорний — перевірте
`tail -n 50 /tuya/data/lvgl_hello.log` і чи лежать шрифти з правильними іменами.

### 7. Перше налаштування після запуску

1. Відкрийте `http://<panel-ip>:8080/` з ПК у тій самій LAN (веб-панель поки без авторизації).
2. Вкладки «Дім» і «Світло» — задайте ID сутностей HA і назви світил; «Огляд» — перевірте стан,
   реле, Wi-Fi; «Екран і датчики» — яскравість, присутність, тему, скрінсейвер, час повернення
   вікон і поріг утримання; «Асистент» — розклад, мікрофон, гучність і pipeline.
3. Встановіть кастомну інтеграцію HA (`custom_components/tpp05_panel`) — див. розділ
   «Home Assistant інтеграція» нижче; у config flow вкажіть `<panel-ip>:8080`.
4. Перевірте, що `/tuya/data/ui/config.ini` має права `600`, а веб-панель недоступна з інтернету.

### 8. Відкат до стокової прошивки

Якщо потрібно повернути Tuya-UI:

```sh
ssh -i ~/.ssh/moes_panel_ed25519 root@<panel-ip> \
    'cp /tuya/data/stock-backup/S99tuya-app.stock /etc/init.d/S99tuya-app; chmod 755 /etc/init.d/S99tuya-app; sync; reboot'
```

Якщо змінювали Wi-Fi через веб-панель і хочете повернути стоковий конфіг:
`cp /tuya/data/stock-backup/wpa_0_8.conf.stock /tuya/data/wpa_0_8.conf`. Радіо EFR32MG21
залишається стоковим, якщо ви його не перепрошивали; після перепрошивки повернення — за
`firmware/stock/README.md`.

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
  до синхронізації `--:--`), білий в обох темах; праворуч у шапці — індикатор мікрофона
  (синій `mic` — асистент і мікрофон увімкнені, сірий `mic` — вимкнений асистент, червоний
  перекреслений `mic_off` — вимкнений мікрофон) і Wi-Fi-іконка; на скрінсейвері — така сама
  іконка мікрофона зверху праворуч. Режим
  інвертора (SBU/SUB, зелений/синій) — у середній картці PV дрібним шрифтом 16 px по
  центру під значенням генерації; іконка попередження інвертора — у її верхньому правому куті
  (червона, коли `Running with Warnings`, інакше зелена галочка). У першій картці під основним
  значенням кВт так само дрібним шрифтом показується споживання будинку з `sensor.vkhid_gr2pw_power`
  (поле `gr2pw_power`, той самий колір, що й основне значення); в її верхньому правому куті —
  червона іконка `transmission-tower-off` (MDI U+F19DD, fallback Material Symbols `grid_off` U+E3EB), коли `binary_sensor.oblenergo_grid` (`home_grid`) = `off`. Для вікна «Інвертор» у той самий MDI-субсет додано `transmission-tower` (U+F0D3E), `home-battery` (U+F1901) і `ev-station` (U+F05F1).
  Блок «Генерація PV»: заголовок по центру, під ним в один рядок «Сьогодні: …» (ліворуч) і «Залишок: …»
  (праворуч), нижче високий графік (224 px) з **динамічною віссю Y** — верхня межа щоразу
  підганяється тісною «круглою» оцінкою (1 / 1.2 / 1.5 / 2 / 2.5 / 3 / 4 / 5 / 6 / 8 × 10ⁿ) під
  максимум видимої історії, тож крива заповнює майже всю висоту; підписи шкали (0.1 / 0.05 / 0)
  і ввесь текст блоку — **білі в обох темах**, включно зі світлою. Унизу екрана — дві
  напівпрозорі кнопки в стилі верхніх карток — **«Світло»** і **«Дім»**. На кнопці «Світло» у
  верхньому правому куті — кругла іконка з обведенням і кількістю увімкнених світил (оранжева в темній темі, чорна у світлій)
  сторінки «Світло» (0–21), оновлюється разом зі станами світил.
  Під карткою батареї — три круглі індикатори: споживання будинку (перший), PV і батарея.
  Шкала споживання будинку — **0–9 кВт** (максимум 9 кВт), дуга заповнюється пропорційно, а колір
  змінюється від зеленого до жовтого/червоного (пороги 30 % і 70 % шкали).
* **Вікна-оверлеї** (BMS, Електрика, Інвертор, Wi-Fi, Світло, Дім, Штори — відкриваються тапом по
  картці/кнопці): оформлення відповідає поточній темі — фон екрана з `bg.bin` і `bg_opa_*`,
  усі картки, панелі й кнопки мають той самий колір і прозорість, що й картки головного
  екрана (`card_bg` теми + `card_opa_dark` / `card_opa_light`, 0–100 %), текст чорний у
  світлій темі й білий у темній. Усі кнопки «Назад» — одна напівпрозора смужка на всю ширину
  екрана (висота 52 px, трохи вища за текст), з іконкою й підписом однакового розміру.
* **Вікно «Інвертор»** — збільшені відступи між картками та рядками; значення — SemiBold, підписи —
  Medium, тому числа/стани виділяються. Внизу два нові блоки:
  «Пріоритет роботи» (`sensor.anenji_anj_11kw_48v_wifi_p_output_source_priority`; іконка MDI
  `transmission-tower` для `PV-Utility-Battery` і `home-battery` для `PV-Battery-Utility`) та
  «Пріоритет зарядки» (`sensor.anenji_anj_11kw_48v_wifi_p_charge_source_priority`, іконка MDI
  `ev-station`); під ними прозоре вікно з трьома картками температур — інвертор, PV і DC-DC
  (`sensor.anenji_anj_11kw_48v_wifi_p_inverter_temperature`, `..._pv_temperature`, `..._dcdc_temperature`).
* **Вікно «Світло»** — сторінка світил через HA REST (`light.turn_on/turn_off`, `brightness_pct`).
  Зверху фіксована смужка «Назад», під нею — вертикально прокручуваний список кімнат:
  «Коридор»: `light.corridor` (яскравість), у ряд `light.corridor_foot_light` | `light.outdoor`,
  `light.garage`, у ряд `light.saray_switch_1` | `light.saray_switch_2`; «Кухня»:
  `light.kukhnia_osnovne` і `light.kitchen_cell_group` (яскравість), у ряд
  `light.kitchen_work_zone_light` і картка датчиків (`sensor.kitchen_temp`,
  `sensor.ble_humidity_3f59c8629421`); далі «Вітальня»: у ряд `light.main_light_switch` |
  `light.garderobna`; «Спальня»: `light.bedroom_top_light`, у ряд `light.bedroom_table_lamp` |
  `light.light_under_bed`, у ряд `light.sonoff_1000e185eb` | `light.sonoff_1000e16600`;
  «Кабінет та серверна»: `light.office_light` на всю ширину з яскравістю («Верхні споти»), у ряд
  `light.serverna_top_light` («Серверна (верх)») | `light.serverna_led` («LED-стрічка»);
  «Ванна»: у ряд `light.bathroom_main_light` («Верхнє світло») | `light.bathroom_mirror_lights`
  («Дзеркало»). Заголовки кімнат у світлій темі — чорні, у темній — білі.
  Картки в стилі «Дім»: іконка лампочки світиться помаранчевим увімкненому стані,
  сірі підписи стану, перемикачі; картки яскравості мають перемикач справа зверху, `%` під назвою
  і слайдер 0–100 %, а тап по назві вмикає/вимикає світило (як і перемикач). Список прокручується
  пальцем; жест прокрутки не перемикає світло — картки реагують на tap лише після відпускання
  без зсуву. Стани оновлюються з HA при відкритті та кожні 5 с, поки вікно відкрите; коли вікно
  закрите, вони опитуються у фоні приблизно кожні 15 с, щоб лічильник на кнопці «Світло» на
  головному екрані був актуальним; після команди діє optimistic hold до 8 с, поки HA не підтвердить
  нове значення. Назви всіх 21 світила редагуються у веб-панелі, вкладка «Світло» (поля
  `light_corridor_name`, `light_corridor_foot_name`, `light_outdoor_name`, `light_garage_name`,
  `light_saray_1_name`, `light_saray_2_name`, `light_kukhnia_name`, `light_cell_name`,
  `light_work_zone_name`, `light_main_living_name`, `light_garderobna_name`,
  `light_bedroom_top_name`, `light_bedroom_table_name`, `light_bed_name`, `light_bed_left_name`,
  `light_bed_right_name`, `light_office_name`, `light_serverna_top_name`,
  `light_serverna_led_name`, `light_bathroom_main_name`, `light_bathroom_mirror_name`),
  і застосовуються без перезапуску.
* **Вікно «Дім»** — дашборд дому на основі даних HA (усі сутності та підписи налаштовуються у
  веб-панелі, вкладка «Дім»): кнопка «← Назад» (спільна смужка на всю ширину), статус підключення + іконка Wi-Fi з назвою мережі в
  одному рядку, версія HA, час і дата (білі в обох темах, включно зі світлою), зменшений логотип у
  стилі Home Assistant (растрований SVG) трохи вище, картка погоди з прогнозом на 3 дні (збільшені
  іконка, температура та опис поточної погоди ліворуч; шрифт температури зменшено до 46 px, щоб
  вміщалися літні значення на кшталт `+38.5°C`), картки «Штори» (горизонтальне двопанельне
  вікно з білою рамою (ліва створка — приблизно 1/3 ширини), карнизом із кульками та двома
  двоколірними шторами з вертикальними складками й підхватами; реальна позиція
  `cover.main_room_curtain`; скло — жива сцена: удень сонце й хмари, уночі місяць і зорі;
  тап відкриває оверлей «Штори у вітальні» — у шапці лише «Назад»,
  без центрального заголовка; кнопки «Відкрити» (іконка `curtains`) / «Закрити» (іконка
  `curtains_closed`); у світлій темі іконки чорні, у темній — сині; маленька квадратна
  піктограма на картці — спрощене вікно зі шторами) і «ТВ», картка клімату (підпис над блоком
  температур, блок поточної/цільової температури з кнопками −/+ опущений нижче, поточна
  температура збільшеним шрифтом, режими Обігрів/Охолодження/Вимк.; замість плашки стану — іконка
  роботи справа зверху: червоний вогонь під час обігріву, синя сніжинка під час охолодження, сіра
  іконка живлення у вимкненому стані/очікуванні; підпис налаштовується полем `home_climate_label`),
  графік споживання електроенергії перенесено вниз сторінки «Електрика»
  (погодинний графік 00:00–24:00; стовпці в темній темі — `0x22C55E`, у світлій — темніший
  `COL_GREEN` `0x1A9C4B`, як смуга заряду батареї на головному екрані). Вікна
  «Дім» і список світил використовують той самий затінений фон і ті самі картки, що й головний екран.
* **Бойлер** (картка внизу сторінки «Дім»): `water_heater.boiler` з режимами
  `eco` / `off` / `performance` / `electric` (кнопки «Еко», «Вимк.», «Буст», «Нагрівання»;
  «Буст» — червона, «Нагрівання» — помаранчева), цільовою температурою з кроком 5 °C і
  шкалою 50–70 °C; значення зберігаються в `sensor.boiler_warm_water_remaining`
  («Нагріто води», L) і `sensor.boiler_u_vannii_bathroom_boiler_time_remaining`
  («Залишилось»). «Нагріто води» фарбується динамічно: 0 — темно-синій, 1–100 —
  помаранчевий, 101–180 — червоний. Іконка `water_heater` у шапці картки червона, коли
  `binary_sensor.boiler_heating_status` = `on`, і сіра в інших станах; якщо сенсор
  «Залишилось» повертає текст без цифр (наприклад, «вода не нагрівається»), показується
  `--`. У картці «Штори»
  шеврон-стрілку прибрано. На графіку «Споживання електроенергії» більше немає рядка «Сьогодні».
* **Скрінсейвер** (вмикається/вимикається у веб-панелі, `screensaver`, типово увімкнено):
  коли екран «спить» (таймаут присутності), замість тьмяного дашборда показується притемнений
  фон (`bg.bin`, непрозорість 150/255 поверх чорного) і великий годинник по центру
  (Inter-SemiBold 128 px); під часом — дата малим шрифтом («П'ятниця 25 грудня») на всю ширину. Внизу екрана — **погода** з HA: іконка й температура, а під ними на окремому рядку по центру — опис стану
  (`weather.home`; сутність `weather.*` вибирається у веб-панелі на вкладці «Екран і датчики», група «Погода на скрінсейвері» —
  світч **«Погода на скрінсейвері»** (`weather_on`) і поле **`weather_entity`** одразу під ним;
  оновлення раз на ~60 с; стани sunny/cloudy/partlycloudy/rainy/pouring/snowy/fog/windy/
  lightning/hail тощо мапляться на український опис та іконку Material Symbols).
  Поки скрінсейвер увімкнено, сон завжди приглушує підсвітку до
  `presence_dim`, а не вимикає її повністю — інакше заставки не було б видно. Пробудження
  (присутність/дотик) повертає дашборд із плавним розворотом яскравості.
* **Голосовий асистент** (локальний wake word → Home Assistant Assist → TTS):
  * wake word **«Алекса»** розпізнається локально на панелі (ESPHome micro-wake-word `alexa` v2 +
    TensorFlow Lite Micro, microfrontend + KISS FFT; `panel-ui/wake/`), без хмарного сервісу;
    після детекції — короткий чімбл і пробудження екрана. Є резервний TCP-режим (`wake_host`/`wake_port`,
    типово `192.168.10.51:10710`; `wakeword_service/` — експериментальний openWakeWord-сервіс);
  * далі `arecord` (16 кГц моно, `test_mic1` = ch0) → HA WebSocket `/api/websocket` →
    `assist_pipeline/run` (STT → conversation → TTS) → завантаження TTS-файлу й відтворення
    (`gst-play-1.0`/`aplay`);
  * обраний у HA **pipeline** («Мовний асистент» у пристрої панелі) зберігається в
    `/tuya/data/ui/assistant_pipeline` і передається в `assist_pipeline/run` (`"pipeline": "<id>"`;
    порожньо — preferred pipeline HA); інтеграція `tpp05_panel` синхронізує вибір через
    `POST /api/assist_pipeline` протягом ~3 с після зміни;
  * повноекранний оверлей на LVGL top layer: «Слухаю… / Говори…», «Відповідаю…», «Не почув…»,
    пульсуючі кільця й хвиля; автозакриття; стани IDLE/LISTENING/THINKING/SPEAKING/ERROR;
  * керування: `assistant_on` (світч асистента), `mic_on` (світч мікрофона), розклад
    `assist_start`–`assist_end` (типово 08:00–21:00 за Києвом); асистент слухає лише коли обидва
    світчі увімкнені й час у вікні; `GET /state.assistant_listen`, `GET /state.mic_muted`;
  * чутливість і звук: `wake_threshold` (50–95 %, типово 70 — поріг середнього скору wake-детектора),
    `mic_gain` (0–100 %, типово 70 — підсилення `ADC ALC Group 2` мікрофона панелі) і `volume`
    (0–100 %, типово 100 — гучність TTS через `gst-play --volume` і чімбла; 0 — повний мут);
  * **фізичний mute**: верхня кнопка біля датчиків перемикає апаратне глушіння мікрофона
    (GPIO17 active-low, червоний LED) — якщо LED світиться, асистент чує лише шум; застосунок
    опитує `SW_MUTE_DEVICE` (gpio-keys `event1`, `EVIOCGSW`, біт 14) кожні 500 мс: іконка стає
    червоною `mic_off` на головному екрані та скрінсейвері, `/state.assistant_listen=0`,
    `arecord`/wake зупиняються; перемикання супроводжується коротким двобарвним сигналом
    (висхідний — unmute, низхідний — mute) і логом `hw mic: muted|unmuted`;
  * іконка в шапці/скрінсейвері: синя `mic` — асистент і мікрофон увімкнені, сіра — вимкнений
    асистент, червона перекреслена `mic_off` — вимкнений мікрофон (програмно або фізичним
    перемикачем);
  * лог: `wake: detect avg=… peak=… cut=…%` (поточний `wake_threshold`),
    `assistant: wake word detected`, `heard: …`, `answer: …`.
* **Плавна яскравість**: усі зміни підсвітки (пробудження за presence/дотиком, автояскравість
  за lux, згасання при засинанні) проходять через 25-мс рампу: ~16% залишкової різниці за тік,
  повний перепад ~0.6–0.9 с — без стрибків; у спокої sysfs не смикається.
* **Фон** (необов'язково): `/tuya/data/ui/bg.bin` — зображення 480×854 RGB565. Непрозорість
  окремо для темної та світлої теми (`bg_opa_dark`, `bg_opa_light`, 0–100 %, у веб-панелі), а прозорість вікон/карток —
  `card_opa_dark` і `card_opa_light` (типово 50 %);
  якщо файлу немає, лишається плаский фон.
* **Оверлеї** (тап по картках): BMS, будинок, інвертор, Wi-Fi, Світло, Дім. Час автоповернення
  задається `overlay_return_sec` (типово 30 с; `0` — не повертати автоматично) у веб-панелі;
  якщо `overlay_hold_dist_mm` > 0 і датчик присутності бачить людину ближче цього порогу, вікно
  не закривається, поки присутність активна. Кнопка «‹» закриває вікно завжди.
  Стрілка перед відсотком акумулятора: зелена вгору з пульсацією під час заряджання, червона вниз під час розряджання.
* **Веб-панель на `:8080`** (без авторизації — тільки LAN):
  * інтерфейс розбито на 5 вкладок: «Огляд» (стан, керування двома реле, мережі та
    діагностика), «Екран і датчики», «Асистент», «Дім», «Світло». Активна вкладка
    запам’ятовується (URL hash + localStorage), біля складних налаштувань є короткі описи,
    форми `/settings` і `/save` зберігають усі поля незалежно від відкритої вкладки;
    налаштування згруповані за змістом (автояскравість, присутність і сон, тема,
    скрінсейвер, погода на скрінсейвері, фон і прозорість вікон, час повернення й утримання вікон,
    режим/розклад асистента,
    розпізнавання/звук, погода й клімат, ТВ і статус HA, енергія); технічні групи сутностей
    згорнуті;
  * сутності HA (104 поля, з підписами; групи «Головний екран», «BMS», «Електрика», «Інвертор», «Дім» — 12 світил домашнього списку, 21 редагована назва сторінки «Світло», системні поля дашборду та `home_grid` для `binary_sensor.oblenergo_grid`) → `POST /save`, `/tuya/data/ui/entities.ini`, застосовується за ~5 с;
  * погода на скрінсейвері: світч `weather_on` і поле `weather_entity` у групі «Погода на скрінсейвері» вкладки «Екран і датчики»; сутність зберігається в `entities.ini` (перезапис одного ключа, решта полів /save не зачіпає);
  * датчики й пороги: автояскравість за lux (логарифмічна крива до `lux_bright_max`, типово 100.00 lx;
    крок lux-налаштувань 0.01 lx), сон за ToF-присутністю (таймаут, яскравість/вимкнення),
    підсвітка скрінсейвера за lux з окремими порогами `screensaver_lux_min`/`screensaver_lux_max`
    і власним діапазоном яскравості `screensaver_bright_min`…`screensaver_bright_max`,
    нічна тема за lux, час автоповернення вікон `overlay_return_sec` (0–3600 с, 0 — не повертати)
    й утримання вікна за присутністю `overlay_hold_dist_mm` (0–4000 мм, 0 — вимкнено)
    → `POST /settings`, `/tuya/data/ui/settings.ini`;
  * **реле**: картка «Реле панелі» на вкладці «Огляд» — стан і кнопки «Увімкнути/Вимкнути» для `KC_CTL1`/`KC_CTL2` (`POST /relay`, `relay=1|2&on=0|1`);
  * **Wi-Fi** (вкладка «Огляд», блок «Мережа»): статус, скан мереж, підключення до нової мережі;
  * **Bluetooth-проксі** (там само): увімк./вимк., назва/зона/порт/ключ шифрування/mDNS/`avoid_wifi` → перезапуск;
  * **Zigbee** (там само): статус моста, підказки, перезапуск моста;
  * **голосовий асистент**: світчі `assistant_on`/`mic_on` і розклад `assist_start`/`assist_end`
    (Київ, `HH:MM`) у формі «Голосовий асистент»; поточний стан («слухає» / «вимкнено…»),
    фізичний mute (`Фізичний mute: увімкнено/вимкнено`) і обраний pipeline (id або «за
    замовчуванням HA») у чипах;
  * **чутливість і звук**: `wake_threshold` (поріг wake word, 50–95 %), `mic_gain` (підсилення
    мікрофона, 0–100 %) і `volume` (гучність асистента, 0–100 %) у групі «Розпізнавання і звук»;
    застосовується за ~5 с (поріг — одразу в детекторі, підсилення — `amixer`, гучність — при
    наступному TTS/чімблі);
  * `GET /state` — JSON із показників датчиків/екрана (для сенсорів HA через REST); містить
    `assistant_listen`, `mic_muted` (1 — фізичний перемикач мікрофона в mute), `relay1`/`relay2`;
  * для HA-інтеграції: `GET /api/settings` (усі налаштування), `POST /api/settings`
    (form-urlencoded, часткове оновлення), `POST /control` (`action=wake|theme_toggle|relay1_on|relay1_off|relay2_on|relay2_off|…`) і
    `GET`/`POST /api/assist_pipeline` (`pipeline=<id>` або порожньо — preferred HA).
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
panel-ui/            C-застосунок LVGL (main.c ~186 КБ), lv_conf.h, Makefile, fonts/
panel-ui/assistant.c, assistant.h
                     голосовий асистент: wake word → HA Assist WebSocket → TTS, оверлей
panel-ui/wake/       локальний wake word (ESPHome micro-wake-word alexa v2 + TFLM), чімбл
custom_components/tpp05_panel/
                     кастомна інтеграція Home Assistant (config flow, сутності, brand/), формат Marketplace/HACS
wakeword_service/    експериментальний хост-сервіс openWakeWord ONNX (TCP fallback, 10710)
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
#    напр. aarch64-linux-musl-cross з https://musl.cc/ — розпакуйте й додайте його bin у PATH

# 3) TFLite Micro (для локального wake word «Алекса»)
git clone --depth 1 https://github.com/tensorflow/tflite-micro.git
cd tflite-micro
make -j4 -f tensorflow/lite/micro/tools/make/Makefile microlite \
  BUILD_TYPE=release_with_logs TARGET=linux TARGET_ARCH=aarch64 \
  TARGET_TOOLCHAIN_ROOT=<шлях-до-тулчейну>/bin/ \
  TARGET_TOOLCHAIN_PREFIX=aarch64-linux-musl-
# → tflite-micro/gen/linux_aarch64_release_with_logs_gcc/lib/libtensorflow-microlite.a
cd ..

# 4) дашборд (Makefile типово бере ../tflite-micro і aarch64-linux-musl-* з PATH)
cd panel-ui
make -j4
# за бажанням — зменшити бінарник:
aarch64-linux-musl-strip -s build/lvgl_hello
# → build/lvgl_hello (статичний aarch64, ~1.4 МБ після strip)
```

`Makefile` очікує `panel-ui/lvgl-9.2.2/` і `libtensorflow-microlite.a` (шлях через `TFLM_DIR` /
`TFLM_LIB`); кроскомпілятор — через `CC`/`CXX`; деталі збірки TFLM — у `panel-ui/wake/README.md`.
`lv_conf.h`: обов'язково `LV_USE_STDLIB_SPRINTF LV_STDLIB_CLIB` (інакше `%0.1f` не форматиться).

Шрифти з `panel-ui/fonts/` — на панель у `/tuya/data/ui/fonts/` (підмножина Material Symbols
вже містить `U+E029`/`U+E02B` для іконок мікрофона; див. `panel-ui/fonts/README.md`).

## Встановлення на панель (довідник файлів)

> Покроковий старт зі стокової прошивки (factory root → dropbear → файли → ребут → відкат) — у розділі «З нуля: стокова панель → наш LVGL (покроково)» вище. Нижче — короткий довідник шляхів і файлів.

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
   * `/tuya/data/ui/fonts/*` (підмножина Material Symbols має містити `mic`/`mic_off`)
   * `/tuya/data/ui/config.ini` (chmod 600) — за `panel/examples/config.ini.example`:
     `ha_url`, `ha_token` (long-lived token HA), `theme_mode=auto|light|dark`;
     опційно `wake_host`/`wake_port` (типово `192.168.10.51:10710`) — TCP-fallback wake-сервісу
   * для голосового асистента: стоковий `/etc/asound.conf` з `pcm.test_mic1` (ch0), `arecord`,
     `gst-play-1.0`/`aplay`; long-lived token HA потрібен для `assist_pipeline/run`; верхня кнопка
     біля датчиків — апаратний mic mute (червоний LED = мікрофон заглушено)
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
`bg_opa_dark` / `bg_opa_light` (0–100 %, застосовується за ~5 с, без перезапуску). `card_opa_dark` /
`card_opa_light` (типово 50 %) — непрозорість карток, панелей і кнопок головного екрана,
сторінок «Дім»/«Світло» та оверлеїв. Без `bg.bin`
працює як раніше (плаский фон).

## Датчики й пороги

`settings.ini` (усі — у веб-панелі):
`auto_brightness`, `bright_min`, `bright_max` (0–255), `presence_on`, `presence_action` (0=зменшити
яскравість, 1=вимкнути підсвітку), `presence_dim`, `presence_timeout` (с), `presence_dist` (мм, сирий
ToF: присутній, якщо `0 < dist < presence_dist`), `lux_theme`, `lux_theme_thresh` (lx, крок 0.01;
поріг темної теми), `lux_bright_max` (lx, крок 0.01; типово 100.00 — при цьому lux яскравість
максимальна, крива `log10(lux+1)/log10(max+1)`),
`assistant_on`, `mic_on` (0/1), `assist_start`, `assist_end` (хвилини від полуночі за Києвом;
у веб-панелі — `HH:MM`, типово 480/1260 = 08:00–21:00), `wake_threshold` (50–95, типово 70),
`mic_gain` (0–100, типово 70), `volume` (0–100, типово 100).
Сира освітленість — `in_illuminance_raw × in_illuminance_scale (0.025)` ([sysfs IIO](https://docs.kernel.org/driver-api/iio/)),
ToF — `in_distance_raw` (scale 1, мм). `bg_opa_dark`, `bg_opa_light` — непрозорість фонового
зображення у % для темної/світлої теми (0 — фон не видно, 100 — повністю; за замовчуванням 100 / 44).
`card_opa_dark`, `card_opa_light` — непрозорість вікон (0–100 %, типово 50).
`screensaver` — 1/0: показувати скрінсейвер під час сну. `screensaver_lux` — 1/0 (типово 1):
підсвітка скрінсейвера реагує на освітленість між власними порогами
`screensaver_lux_min` (типово 0.00 lx) і `screensaver_lux_max` (типово 10.00 lx), крок 0.01 lx,
логарифмічна крива `(log10(lux+1) − log10(min+1)) / (log10(max+1) − log10(min+1))`;
яскравість = `screensaver_bright_min` (0–255, типово 10) … `screensaver_bright_max` (0–255, типово 96),
окремий верхній рівень підсвітки скрінсейвера (не прив'язаний до `presence_dim`); `max` завжди > `min`;
вимкнений `screensaver_lux` або немає lux — фіксований `presence_dim`.
`weather_on` — 1/0: показувати блок погоди внизу скрінсейвера.
Пробудження по дотику не «продавлює» кнопку
(`lv_indev_wait_release`). `GET /state` → `{"lux":…,"distance_mm":…,"presence":0|1,"brightness":…,"sleeping":…,"dark":…,"theme_mode":…,"ha_fail":…,"assistant_listen":0|1,"mic_muted":0|1}` —
можна вішати як HA REST-сенсори; кастомна інтеграція `tpp05_panel` робить це автоматично (див. нижче).

## Home Assistant інтеграція (`tpp05_panel`)

Кастомна інтеграція для HA лежить у `custom_components/tpp05_panel/` (v0.2.11, домен
`tpp05_panel`). Опитує панель раз на 3 с (`GET /state` + `GET /api/settings`), а керує через
`POST /api/settings` (form-urlencoded, часткове оновлення), `POST /control` (`wake`, `theme_toggle`)
і `POST /api/assist_pipeline` (id обраного Assist pipeline). Під час короткого перезапуску
застосунку панелі (деплой, reboot) координатор до 90 с віддає останні відомі дані, щоб не
засмічувати журнал HA помилками `UpdateFailed`; після цього переходить на рідший retry (30 с).
Створює один пристрій
`TPP05 Panel (<host>)` з усіма сутностями; працює по локальній мережі, без хмари.

Пристрій є **Assist-сателітом** HA: платформа `assist_satellite` додає сутність
`assist_satellite` (idle/listening/processing/responding — стан веде сама панель, тому в HA вона
показує `idle`; локальний wake word і потокове аудіо лишаються на панелі), а `select` «Мовний
асистент» — вибір pipeline (той самий механізм, що `assistant` у ESPHome-сателітів: `preferred`
або один із pipeline HA). Після вибору інтеграція передає id pipeline на панель; панель
використовує його в наступному `assist_pipeline/run`. Приміщення (area) задається для пристрою
панелі в HA — сателіт успадковує area пристрою.

### Встановлення з Marketplace або HACS

<!-- ha-marketplace:exclude-start -->
[![Open your Home Assistant instance and open a repository in the Marketplace.](https://my.home-assistant.io/badges/hacs_repository.svg)](https://my.home-assistant.io/redirect/hacs_repository/?owner=WildeRNS&repository=moes-tpp05-panel&category=integration)

Кнопка відкриває репозиторій у Marketplace (Home Assistant 2026.11+) або в HACS (старіші
версії). Якщо Marketplace ще не знає репозиторій, він запропонує додати його з посилання;
для цього потрібне підключення GitHub.

**Marketplace:** натисніть кнопку вище → **Add from link** / **Install** → дочекайтеся релізу
`v0.2.11` і встановіть його. **HACS:** у HACS відкрийте меню → **Custom repositories** →
`https://github.com/WildeRNS/moes-tpp05-panel`, category **Integration** → **Add** → знайдіть
**MOES TPP05 Panel** → **Download**.

**Вручну (для розробки):**

```sh
cp -r custom_components/tpp05_panel /config/custom_components/
# у цьому хості /config = /mnt/homeassistant
```

Після встановлення/оновлення перезапустіть Home Assistant, потім:
**Налаштування → Пристрої та служби → Додати інтеграцію → MOES TPP05 Panel** → host і port
панелі (типово `192.168.5.140:8080`). Config flow перевіряє `GET /state` (мусить бути `lux`).

Brand-іконка та лого лежать у `custom_components/tpp05_panel/brand/`: `icon.png` 256×256,
`icon@2x.png` 512×512, `logo.png` 512×256, `logo@2x.png` 1024×512. Зараз іконка й лого
**тимчасові**, зроблені з мокапа панелі.
<!-- ha-marketplace:exclude-end -->

### Сутності

| Платформа | Сутності |
|---|---|
| `sensor` | `lux` (Освітленість), `distance_mm` (Відстань), `brightness` (Яскравість екрана) |
| `binary_sensor` | `presence` (Присутність), `sleeping` (Екран спить), `dark` (Темна тема), `wifi` (Wi-Fi), `ha_fail` (Помилка зв'язку з HA), `mic_muted` (Фізичний mute мікрофона) |
| `switch` | `auto_brightness`, `presence_on`, `lux_theme`, `screensaver`, `screensaver_lux` (Підсвітка скрінсейвера за lux), `weather_on`, `assistant_on` (Голосовий асистент), `mic_on` (Мікрофон), `relay_1` (Реле 1), `relay_2` (Реле 2) |
| `number` | `bright_min`, `bright_max`, `presence_dim`, `presence_timeout`, `presence_dist`, `lux_theme_thresh` (lx, 0.01–1000, крок 0.01), `lux_bright_max` (lx, 0.10–1000, крок 0.01, типово 100.00), `screensaver_lux_min` (lx, 0.00–999.99, крок 0.01, типово 0.00), `screensaver_lux_max` (lx, 0.01–1000, крок 0.01, типово 10.00), `screensaver_bright_min` (0–255, типово 10), `screensaver_bright_max` (0–255, типово 96), `bg_opa_dark`, `bg_opa_light`, `card_opa_dark`, `card_opa_light`, `overlay_return_sec` (Час повернення вікна, 0–3600 с), `overlay_hold_dist_mm` (Утримувати вікно, якщо відстань ≤, 0–4000 мм), `volume` (Гучність асистента, 0–100 %) |
| `select` | `theme_mode` (`auto`/`light`/`dark`), `presence_action` (Приглушити / Вимкнути підсвітку), `pipeline` (Мовний асистент — вибір pipeline HA; `preferred` або назва pipeline) |
| `assist_satellite` | сателіт Assist на пристрої панелі (видно в Assist-пристроях HA; area успадковує від пристрою) |
| `text` | `weather_entity` (Погода — сутність HA, напр. `weather.home`) |
| `time` | `assist_start`, `assist_end` (розклад асистента, Київ) |
| `button` | `wake` (Пробудити екран), `theme_toggle` (Перемкнути тему) |

Наприклад, `switch.assistant_on` / `switch.mic_on` вмикають голосового асистента й мікрофон,
`time.assist_start` / `time.assist_end` задають вікно роботи, `number.volume` — гучність
асистента, `button.wake` будить екран, а
`binary_sensor.ha_fail` сигналізує про втрату зв'язку панелі з HA.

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
* Голосовий асистент: wake-word модель — ESPHome micro-wake-word-models `v2/alexa.tflite`
  (Apache-2.0, Kevin Ahrendt), TensorFlow Lite Micro + microfrontend (Apache-2.0), KISS FFT
  (BSD-3-Clause); див. `panel-ui/wake/README.md`. `wakeword_service/` — адаптація openWakeWord 0.6.0
  (Apache-2.0, David Scripka) і моделі openWakeWord v0.5.1; див. `wakeword_service/NOTICE_openwakeword.md`.
* Проєкт не пов'язаний із Tuya, MOES, Silicon Labs. Використовуйте на свій ризик.
