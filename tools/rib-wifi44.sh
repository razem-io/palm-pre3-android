#!/system/bin/sh
# No setup wizard here. Without these two the phone counts as locked: the
# browser closes itself at once.
/system/bin/sh /system/bin/settings put global device_provisioned 1
/system/bin/sh /system/bin/settings put secure user_setup_complete 1
# The chip needs a moment to load its firmware.
i=0
while [ ! -e /sys/class/net/wlan0 ] && [ $i -lt 20 ]; do sleep 1; i=$((i+1)); done
# Installed, the switch in the settings decides, except at the first start.
if [ ! -e /data/rib-log ]; then
    on=$(/system/bin/sh /system/bin/settings get global wifi_on)
    if [ -e /data/misc/rib-started ]; then case "$on" in 1*|2*) ;; *) exit;; esac; fi
    echo 1 > /data/misc/rib-started
fi
[ -e /sys/class/net/wlan0 ] && exec /system/bin/sh /system/bin/svc wifi enable
