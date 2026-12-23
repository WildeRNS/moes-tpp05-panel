# Zigbee firmware for the MOES Smart Panel radio (EFR32MG21)

Custom firmware for the Zigbee radio inside the MOES Smart Panel (board: Tuya TPP05-Z-US,
radio: Silicon Labs EFR32MG21A020F768IM32). Built with the official Silicon Labs Simplicity
SDK 2026.6.2, using the panel's real radio pins.

Article: https://robolegion.com/moes-smart-panel-taming-the-zigbee-radio/

| File | What it is | Tested on the panel |
|---|---|---|
| `tpp05-zigbee-ncp-sdk2026.6.2.gbl` | Zigbee **NCP** (EmberZNet 9.1.2, EZSP v19). Home Assistant (ZHA or Zigbee2MQTT) runs the network through it, so the panel can be your coordinator. | **Yes** |
| `tpp05-zigbee-router-sdk2026.6.2.gbl` | Standalone Zigbee **router**. Joins your existing network and extends it. Shows up as `RoboLegion` / `TPP05-Router` (Range Extender + Green Power proxy). | **Yes** |
| `tpp05-multipan-rcp-sdk2026.6.2.gbl` | 802.15.4 **multiprotocol RCP** over CPC, the same design as Tuya's stock firmware. Needs `cpcd`, `zigbeed` and/or `otbr-agent` from the same SDK release on the host. | No, built only |
| `tpp05-thread-rcp-sdk2026.6.2.gbl` | **OpenThread RCP** (Spinel over HDLC) for `otbr-agent`. | No, built only |
| `tpp05-zigbee-ncp-thread-rcp-sdk2026.6.2.gbl` | **Zigbee NCP + OpenThread RCP** over one CPC UART: EZSP and Spinel at the same time, no `zigbeed`. Needs `cpcd` from the same SDK release. | No, built only |

All five are `.gbl` images for the radio's **Gecko Bootloader** (v1.9.2 on this panel). The
bootloader itself is not replaced, so a wrong image is never fatal: you can always re-enter
the bootloader and flash something else. The stock firmware is available separately
(see the article) if you want to go back.

The NCP and the router were tested on one unit of this panel. The other three build with the same
board definition and pins but have not been run on the hardware. Use at your own risk.

## Radio settings

| | |
|---|---|
| UART on the panel | `/dev/ttyS0`, **460800** 8N1, RTS/CTS flow control (all five images) |
| Bootloader UART | `/dev/ttyS0`, **115200** 8N1, XMODEM |
| Antenna | RF path 1 |

## Flashing through the bootloader (as root on the panel)

1. Stop Tuya's Zigbee stack. `/tuya/app/bin/matter.sh start` restarts it every few seconds,
   so kill that script first, then `cpcd`, `zigbeed` and `socat`. A reboot brings the stock
   stack back.
2. Enter the bootloader with Tuya's own GPIO tool:

   ```sh
   export PATH=/tuya/app/bin:$PATH
   zigbee_mod hard_reset_init; zigbee_mod bootloader_init
   zigbee_mod bootloader_enable
   zigbee_mod hard_reset_recovery 0.1 0.3
   zigbee_mod bootloader_disable
   ```

3. Open `/dev/ttyS0` at 115200 with RTS/CTS. The bootloader shows a menu:
   `1. upload gbl`, `2. run`, `3. ebl info`. Choose `1` and send the `.gbl` with any XMODEM
   sender (for example `sx` from lrzsz). I bridge the UART to a PC and send it from there.
4. Choose `2` to run the new firmware, then give the radio a reset:

   ```sh
   zigbee_mod bootloader_disable; zigbee_mod hard_reset_recovery 0.1 0.3
   ```

## Using the NCP with Home Assistant

Expose the UART on the network, for example:

```sh
stty -F /dev/ttyS0 460800 raw -echo crtscts -hupcl clocal
/tuya/app/bin/socat TCP-LISTEN:6638,reuseaddr,nodelay /dev/ttyS0
```

- ZHA: radio type **EZSP**, path `socket://<panel-ip>:6638`
- Zigbee2MQTT: `adapter: ember`, `port: tcp://<panel-ip>:6638`

Tuya's startup script installs an iptables policy that drops unknown ports. Open 6638 if
Home Assistant cannot connect. Older bellows versions only speak up to EZSP v17, so use a
current Home Assistant.

## Using the router

After flashing, the router looks for an open network at boot and retries every 30 seconds.
It never forms a network of its own. Open "Add device" in ZHA (or "Permit join" in
Zigbee2MQTT) and it joins as `TPP05-Router`.

The radio keeps its network data (NVM3) across a firmware flash. If it was already joined
with another firmware, remove the old device in Home Assistant first (this sends a leave),
then add it again so it is interviewed cleanly.
