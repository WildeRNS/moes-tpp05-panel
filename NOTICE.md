# Third-party notices

This repository contains or depends on third-party work:

* **LVGL 9.2.2** — MIT, https://github.com/lvgl/lvgl (fetched at build time, not vendored here).
* **Inter** fonts (`panel-ui/fonts/Inter-*.ttf`) — SIL Open Font License 1.1, https://github.com/rsms/inter — see `panel-ui/fonts/LICENSE-Inter.txt`.
* **Material Symbols Outlined** subset (`panel-ui/fonts/MaterialSymbolsOutlined-subset.ttf`) — Apache License 2.0, https://fonts.google.com/icons — see `panel-ui/fonts/LICENSE-MaterialSymbols.txt`.
* **btproxy** (installed on the panel, not vendored here) — https://github.com/yuzi-co/btproxy (v0.11.0, MIT).
* **dropbear** (installed on the panel, not vendored here) — https://github.com/sagemathinc/dropbear releases (MIT-style).
* **EFR32MG21 radio images** in `firmware/` — built by Konstantin Severov (robolegion.com) from the official Silicon Labs
  Simplicity SDK 2026.6.2 and published by him for owners of the same panel; the stock dump in `firmware/stock/` is his
  read-out of the original Tuya radio. Included here as-is because Yandex Disk is blocked in Ukraine.
  Source article: https://robolegion.com/moes-smart-panel-taming-the-zigbee-radio/ . Not covered by this repository's MIT licence;
  all rights remain with the respective authors. Takedown request -> open an issue.
