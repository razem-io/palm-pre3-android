#!/system/bin/sh
# Report only the active component class, never window titles or field data.
focus() {
    dumpsys window windows | while read line; do
        case "$line" in
            mCurrentFocus=*local.rib.input/*) echo 1; break;;
            mCurrentFocus=*com.android.launcher/*) echo 2; break;;
            mCurrentFocus=*) echo 0; break;;
        esac
    done
}
before=$(focus)
[ "$before" = 1 ] || exit 1
if [ "$(getprop sys.rib.home)" = 2 ]; then
    # Center of the Home button on the 480x800 Pre 3.
    /system/bin/sh /system/bin/input tap 240 764
else
    /system/bin/sh /system/bin/input keyevent 3
fi
sleep 1
first=$(focus)
if [ "$first" = 1 ] && [ "$(getprop sys.rib.home)" = 1 ]; then
    /system/bin/sh /system/bin/content insert --uri content://settings/secure --bind name:s:device_provisioned --bind value:i:1
    sleep 1
    /system/bin/sh /system/bin/input keyevent 3
    sleep 1
fi
last=$(focus)
echo "$before ${first:-0} ${last:-0}" >/data/rib-home
