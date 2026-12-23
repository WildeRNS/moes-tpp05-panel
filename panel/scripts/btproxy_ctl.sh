#!/bin/sh
# btproxy (ESPHome-compatible BLE proxy) control script for MOES TPP05 panel
CONF=/tuya/data/ui/btproxy.conf
LOG=/tuya/data/btproxy.log
BIN=/tuya/data/bin/btproxy

val() { sed -n "s/^$1=//p" "$CONF" 2>/dev/null | head -1; }

stop() { killall btproxy 2>/dev/null; sleep 1; }

start() {
	[ "$(val enabled)" = "1" ] || { echo "disabled"; return 0; }
	pidof btproxy >/dev/null 2>&1 && return 0
	[ -x "$BIN" ] || { echo "no binary"; return 1; }
	NAME=$(val name); [ -z "$NAME" ] && NAME=tpp05-panel
	AREA=$(val area)
	PORT=$(val port); [ -z "$PORT" ] && PORT=6053
	KEY=$(val enc_key)
	if [ "$(val mdns)" = "1" ]; then MDNS=true; else MDNS=false; fi
	set -- -name "$NAME" -listen ":$PORT" -mdns=$MDNS -update-check=false
	[ -n "$AREA" ] && set -- "$@" -area "$AREA"
	[ -n "$KEY" ] && set -- "$@" -encryption-key "$KEY"
	if [ "$(val avoid_wifi)" = "1" ]; then
		FREQ=$(/usr/sbin/wpa_cli -i wlan0 status 2>/dev/null | sed -n 's/^freq=//p' | head -1)
		if [ -n "$FREQ" ] && [ "$FREQ" -ge 2412 ] 2>/dev/null && [ "$FREQ" -le 2472 ]; then
			CH=$(( (FREQ - 2407) / 5 ))
			set -- "$@" -avoid-wifi "$CH"
		fi
	fi
	setsid "$BIN" "$@" >> "$LOG" 2>&1 < /dev/null &
	sleep 2
	echo "btproxy: $(pidof btproxy)"
}

case "$1" in
  start) start ;;
  stop) stop ;;
  restart) stop; start ;;
  status) pidof btproxy >/dev/null 2>&1 && echo running || echo stopped ;;
  *) echo "usage: $0 {start|stop|restart|status}"; exit 1 ;;
esac
