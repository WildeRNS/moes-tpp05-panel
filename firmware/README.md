# Прошивки радіо EFR32MG21

Ці файли — **не наш код**. Це образи, які автор статті
[«MOES Smart Panel — Taming the Zigbee Radio»](https://robolegion.com/moes-smart-panel-taming-the-zigbee-radio/)
(Konstantin Severov, 26.11.2026) зібрав з офіційного Silicon Labs Simplicity SDK 2026.6.2
і виклав для власників тієї ж панелі (MOES TPP05-Z-US / CCP-US-AVS).

Сюди вони покладені тому, що Яндекс.Диск, куди автор їх виклав, заблокований в Україні.
Файли перенесені байт-в-байт, контрольні суми збігаються з `SHA256SUMS` і метаданими
публічного API Яндекс.Диска (`md5`/`sha256`). Якщо автор проти — відкрийте issue, приберемо.

| Тека | Що |
|---|---|
| `robolegion-sdk2026.6.2/` | 5 образів, зібраних з Simplicity SDK 2026.6.2 (разом з `README.md` автора): `tpp05-zigbee-ncp-sdk2026.6.2.gbl` (EmberZNet 9.1.2 NCP, EZSP v19 — **прошито в панель**), `tpp05-zigbee-router-…`, `tpp05-multipan-rcp-…`, `tpp05-thread-rcp-…`, `tpp05-zigbee-ncp-thread-rcp-…` |
| `stock/` | стокове: `efr32mg21-flash.bin` (повний дамп 768 КБ, для SWD/ST-LINK), `stock-tuya-rcp-gsdk4.2.3.gbl` (Tuya multiprotocol RCP, для Gecko Bootloader) + `README.md` автора |

Перевірка: `(cd robolegion-sdk2026.6.2 && sha256sum -c SHA256SUMS)`, так само для `stock/`.

Оригінальні zip-и (з яких це розпаковано) — на Яндекс.Диску автора:
`disk.yandex.com/d/AQV52IhAO4ZKXQ` (SDK 2026.6.2), `disk.yandex.com/d/KrbVhK-LCef9ew` (stock).
