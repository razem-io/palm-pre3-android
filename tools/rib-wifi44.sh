#!/system/bin/sh
# The chip needs a moment to load its firmware.
i=0
while [ ! -e /sys/class/net/wlan0 ] && [ $i -lt 20 ]; do sleep 1; i=$((i+1)); done
[ -e /sys/class/net/wlan0 ] && exec /system/bin/sh /system/bin/svc wifi enable
