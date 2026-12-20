#!/system/bin/sh
# Once, after the very first start: there is no setup wizard, and without
# these two settings the phone counts as locked.
[ -e /data/misc/rib-started ] && exit
settings put global device_provisioned 1 &&
settings put secure user_setup_complete 1 &&
svc wifi enable &&
echo 1 > /data/misc/rib-started
