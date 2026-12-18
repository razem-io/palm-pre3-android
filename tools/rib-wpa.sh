#!/system/bin/sh
# Jelly Bean rewrites ctrl_interface to the interface name. The stock Linux
# supplicant resolves a relative directory against the working directory.
cd /data/misc/wifi || exit 1
exec /system/rib/ld --library-path /system/rib/lib /system/rib/wpa_supplicant -Dwext -iwlan0 -c/data/misc/wifi/wpa_supplicant.conf -qq
