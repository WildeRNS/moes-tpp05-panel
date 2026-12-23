#!/usr/bin/env python3
"""Flashing an EFR32MG21 image (.gbl) into the MOES TPP05-Z(US) Zigbee radio
through its Gecko Bootloader UART XMODEM interface, from the panel's Linux side.

This is the procedure that was actually used on 2026-12-23 (tpp05-zigbee-ncp-sdk2026.6.2.gbl,
1697 XMODEM-CRC blocks, 0 retries, ~40 s over an SSH pipe). It is kept here as a reference.

Prerequisites
  * SSH root access to the panel (dropbear, see README).
  * The .gbl uploaded to the panel, e.g. /tmp/ncp.gbl  (sha256 matches SHA256SUMS).
  * No process holds /dev/ttyS0 (cpcd/zigbeed/socat must not be running).

Usage
  python3 xmodem_flash.py --host 192.168.5.140 --key ~/.ssh/moes_panel_ed25519 \
      --gbl firmware/robolegion-sdk2026.6.2/tpp05-zigbee-ncp-sdk2026.6.2.gbl

The bootloader menu ("BL > ") is printed only once right after reset, so the reader has to be
opened BEFORE the GPIO reset sequence is executed.
"""
import argparse
import os
import select
import subprocess
import sys
import time

SSH_OPTS = ["-o", "StrictHostKeyChecking=no", "-o", "UserKnownHostsFile=/dev/null",
            "-o", "ConnectTimeout=5"]
GPIO_SEQ = ("export PATH=/tuya/app/bin:$PATH; zigbee_mod hard_reset_init; zigbee_mod bootloader_init; "
            "zigbee_mod bootloader_enable; zigbee_mod hard_reset_recovery 0.1 0.3; zigbee_mod bootloader_disable")
READER_CMD = ("stty -F /dev/ttyS0 115200 raw -echo crtscts -hupcl clocal; "
              "exec /tuya/app/bin/socat - /dev/ttyS0")


def crc16(data: bytes) -> int:
    crc = 0
    for b in data:
        crc ^= b << 8
        for _ in range(8):
            crc = ((crc << 1) ^ 0x1021) & 0xFFFF if crc & 0x8000 else (crc << 1) & 0xFFFF
    return crc


def xmodem_packet(seq: int, chunk: bytes) -> bytes:
    chunk = chunk + b"\x1a" * (128 - len(chunk))
    c = crc16(chunk)
    return bytes([1, seq & 0xFF, 0xFF - (seq & 0xFF)]) + chunk + bytes([c >> 8, c & 0xFF])


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--host", default="192.168.5.140")
    ap.add_argument("--key", default=os.path.expanduser("~/.ssh/moes_panel_ed25519"))
    ap.add_argument("--gbl", required=True, help="local .gbl file")
    args = ap.parse_args()
    ssh = ["ssh", "-i", args.key] + SSH_OPTS + [f"root@{args.host}"]
    gbl = open(args.gbl, "rb").read()

    p = subprocess.Popen(ssh + [READER_CMD], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                         stderr=subprocess.DEVNULL, bufsize=0)
    fd = p.stdout.fileno()

    def rd(timeout=0.2):
        r, _, _ = select.select([fd], [], [], timeout)
        return os.read(fd, 4096) if r else b""

    def wait_for(patterns, timeout=10):
        buf = b""
        t0 = time.time()
        while time.time() - t0 < timeout:
            ch = rd()
            if ch:
                buf += ch
            for pt in patterns:
                if pt in buf:
                    return buf, pt
        return buf, None

    def send(data):
        p.stdin.write(data)
        p.stdin.flush()

    def wait_byte(timeout=2.0):
        buf = b""
        t0 = time.time()
        while time.time() - t0 < timeout:
            ch = rd(0.2)
            if ch:
                buf += ch
            for code, byte in ((6, b"\x06"), (21, b"\x15"), (24, b"\x18")):
                if byte in buf:
                    return code
        return None

    try:
        time.sleep(0.6)
        subprocess.run(ssh + [GPIO_SEQ], check=True)
        buf, pt = wait_for([b"BL > "], 8)
        if not pt:
            sys.exit(f"no bootloader prompt, got: {buf!r}")
        send(b"1\n")
        buf, pt = wait_for([b"C", b"abort", b"NAK"], 8)
        if not pt or pt != b"C":
            sys.exit(f"no XMODEM 'C', got: {buf!r}")

        off, seq, blocks = 0, 1, 0
        while off < len(gbl):
            chunk = gbl[off:off + 128]
            ok = False
            for _ in range(12):
                send(xmodem_packet(seq, chunk))
                if wait_byte() == 6:
                    ok = True
                    break
            if not ok:
                sys.exit(f"XMODEM failed at block {blocks + 1} (offset {off})")
            off += 128
            seq = (seq + 1) & 0xFF
            blocks += 1
            if blocks % 200 == 0:
                print(f"block {blocks}/{len(gbl)//128 + 1}", flush=True)
        print("sent", blocks, "blocks")

        for _ in range(10):
            send(b"\x04")
            buf, pt = wait_for([b"\x06", b"BL > "], 2.5)
            if pt:
                break
        else:
            sys.exit("no ACK after EOT")
        # "Serial upload complete" + menu; choose 2 = run
        wait_for([b"BL > "], 5)
        send(b"2\n")
        time.sleep(1.0)
        print("done: image uploaded and started; restoring 460800 8N1 RTS/CTS")
    finally:
        p.kill()


if __name__ == "__main__":
    main()
