# Шрифти

| Файл | Джерело | Ліцензія |
|---|---|---|
| `Inter-Medium.ttf`, `Inter-SemiBold.ttf` | https://github.com/rsms/inter | SIL OFL 1.1 (`LICENSE-Inter.txt`) |
| `MaterialSymbolsOutlined-subset.ttf` | Material Symbols Outlined (Google Fonts), підмножина | Apache-2.0 (`LICENSE-MaterialSymbols.txt`) |

Підмножина зроблена з повного `MaterialSymbolsOutlined.ttf` (у репо не входить — ~10 МБ):

```sh
pip install --user fonttools
pyftsubset MaterialSymbolsOutlined.ttf \
  --unicodes=U+E000,U+E518,U+E51C,U+E56D,U+E5CA,U+E5CB,U+E5D5,U+E5D8,U+E5DB,U+E63C,U+E63E,U+E646,U+E648,U+E88A,U+E897,U+EC0F,U+EF19,U+F255 \
  --output-file=MaterialSymbolsOutlined-subset.ttf
```

Гліфи: E63E wifi, E648 wifi_off, E5D5 refresh, E897 lock, E518 light_mode, E51C dark_mode, E5CA check, E5CB arrow_back, E5D8 chevron_right, E5DB chevron_left, E63C battery_full, E646 battery_std, E88A home, E000/E56D/EC0F/EF19/F255 — інші іконки інтерфейсу (див. `main.c`, `\uXXXX`).

На панелі лежать у `/tuya/data/ui/fonts/`.
