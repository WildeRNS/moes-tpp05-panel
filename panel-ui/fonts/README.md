# Шрифти

| Файл | Джерело | Ліцензія |
|---|---|---|
| `Inter-Medium.ttf`, `Inter-SemiBold.ttf` | https://github.com/rsms/inter | SIL OFL 1.1 (`LICENSE-Inter.txt`) |
| `MaterialSymbolsOutlined-subset.ttf` | Material Symbols Outlined (Google Fonts), підмножина | Apache-2.0 (`LICENSE-MaterialSymbols.txt`) |
| `MaterialDesignIcons-subset.ttf` | Material Design Icons (`@mdi/font` 7.4.47), підмножина | Apache-2.0 (`LICENSE-MaterialDesignIcons.txt`) |

Підмножина зроблена з повного `MaterialSymbolsOutlined.ttf` (у репо не входить — ~10 МБ):

```sh
pip install --user fonttools
pyftsubset MaterialSymbolsOutlined.ttf \
  --unicodes=U+E000,U+E0F0,U+E1F9,U+E284,U+E2BD,U+E430,U+E518,U+E51C,U+E56D,U+E5CA,U+E5CB,U+E5D5,U+E5D8,U+E5DB,U+E63C,U+E63E,U+E646,U+E648,U+E80F,U+E818,U+E88A,U+E897,U+E8AC,U+E9B1,U+EA05,U+EA0B,U+EB3B,U+EBDB,U+EC0F,U+EC1D,U+EC1E,U+EF19,U+EFD8,U+F172,U+F176,U+F255,U+E029,U+E02B,U+E3EB,U+E1FF,U+E333,U+E798,U+E923,U+F076 \
  --output-file=MaterialSymbolsOutlined-subset.ttf
```

Гліфи: E0F0 lightbulb («Світло»), E284 water_heater (іконка бойлера), E3EB grid_off (старий fallback для відсутності міської мережі), E8AC power_settings_new, E430 wb_sunny, E1F9 bedtime, F172 partly_cloudy_day, E2BD cloud, F176 rainy, E80F snowing, EB3B ac_unit, E818 foggy, EFD8 air, EBDB thunderstorm, E9B1 hail (погода на скрінсейвері), E63E wifi, E648 wifi_off, E5D5 refresh, E897 lock, E518 light_mode, E51C dark_mode, E5CA check, E5CB arrow_back, E5D8 chevron_right, E5DB chevron_left, E63C battery_full, E646 battery_std, E88A home, E029 mic (синя іконка асистента), E02B mic_off (червона іконка вимкненого мікрофона), EC1D curtains_closed / EC1E curtains (кнопки «Закрити»/«Відкрити» у вікні штор), E000/E56D/EC0F/EF19/F255 — інші іконки інтерфейсу (див. `main.c`, `\uXXXX`).

`MaterialDesignIcons-subset.ttf` містить лише гліф `U+F19DD` — `transmission-tower-off` (немає міської мережі). Він зроблений з `@mdi/font` 7.4.47:

```sh
pyftsubset materialdesignicons-webfont.ttf \
  --unicodes=U+F19DD \
  --output-file=MaterialDesignIcons-subset.ttf
```

Якщо файл відсутній або не завантажується, `main.c` повертається до `grid_off` (`U+E3EB`) з Material Symbols.

На панелі лежать у `/tuya/data/ui/fonts/`.
