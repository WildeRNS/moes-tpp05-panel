#!/bin/sh
# Zigbee NCP (EmberZNet EZSP) UART -> TCP bridge for ZHA / Zigbee2MQTT.
# Radio: EFR32MG21 on /dev/ttyS0, 460800 8N1 RTS/CTS. Client: socket://<panel-ip>:6638
while true; do
	stty -F /dev/ttyS0 460800 raw -echo crtscts -hupcl clocal 2>/dev/null
	/tuya/app/bin/socat TCP-LISTEN:6638,reuseaddr,nodelay,fork /dev/ttyS0 >/dev/null 2>&1
	sleep 1
done
