# MOES Smart Panel (Tuya TPP05-Z-US) — EFR32MG21 Zigbee radio, stock firmware

Stock firmware of the panel's Zigbee/Thread radio, read over SWD from a MOES CCP-US-AVS
(board: Tuya TPP05-Z-US). The radio chip is a Silicon Labs **EFR32MG21A020F768IM32**
(768 KB flash, 64 KB RAM). The stock image is not stored anywhere on the panel's own
flash, so this dump is the only way to get it back after you overwrite the radio.

Article: "MOES Smart Panel — Taming the Zigbee Radio" on robolegion.com.

## Files

| File | What it is |
|---|---|
| `efr32mg21-flash.bin` | Full main flash, `0x00000–0xC0000` (768 KB): bootloader + application + NVM3 |
| `stock-tuya-rcp-gsdk4.2.3.gbl` | The stock application only, packed as a GBL for the Gecko Bootloader |

Flash layout inside `efr32mg21-flash.bin`:

| Range | Content |
|---|---|
| `0x00000–0x04000` | Gecko Bootloader v1.9.2 (UART XMODEM, 115200 8N1) |
| `0x04000–0x37780` | Tuya multiprotocol RCP, Gecko SDK 4.2.3 (CPC v4.2.3), app type 0x22 |
| `0xB0000` | 12 bytes of Tuya data (placeholder `"00000000"`) |
| `0xB4000–0xBE000` | NVM3, empty (the stock design keeps the Zigbee network on the Linux side) |

The GBL's payload is byte-identical to `0x04000–0x37780` of the full dump. It is a plain,
unsigned, uncompressed GBL v3 (HEADER, APPLICATION, PROG at 0x4000, METADATA, END + CRC-32).

Not included on purpose: the chip's DEVINFO page (it holds the unit's unique EUI64) and the
USERDATA page (empty on this unit). Nothing in these two files identifies the unit, and no
Zigbee network key is stored in the radio.

## Restoring

**Application only, through the radio's bootloader (no SWD needed).** The bootloader is never
replaced by an application flash, so this path always stays available:

1. On the panel, stop Tuya's radio stack first (`/tuya/app/bin/matter.sh` restarts
   `cpcd`/`zigbeed` every few seconds otherwise).
2. Enter the bootloader: hold the radio's bootloader pin low (sysfs `gpio0`, active low),
   pulse its reset (sysfs `gpio2`, active low), then release the bootloader pin.
3. On `/dev/ttyS0` at 115200 8N1 the menu `1. upload gbl / 2. run / 3. ebl info` appears.
   Choose `1` and send `stock-tuya-rcp-gsdk4.2.3.gbl` with any XMODEM sender, then `2` to run.
4. Reboot the panel; Tuya's stack (`cpcd` + `zigbeed`) starts again on its own.

**Full flash over SWD.** Pads `ZIG_DIO` / `ZIG_CLK` / `GND` on the back of the board; the
debug port is not locked. Write `efr32mg21-flash.bin` at address 0 with a tool that has a
Series-2 (EFR32xG21) flash driver, e.g. Simplicity Commander or a recent OpenOCD.

Status: the dump was read twice and compared; the GBL has been checked structurally and against
the dump, but restoring stock with it has not been tested on hardware yet.

## Checksums

See `SHA256SUMS` (`sha256sum -c SHA256SUMS`).
