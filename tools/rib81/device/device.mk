DEVICE_PACKAGE_OVERLAYS += device/palm/rib/overlay
PRODUCT_AAPT_CONFIG := normal
PRODUCT_AAPT_PREF_CONFIG := hdpi
TARGET_SCREEN_WIDTH := 480
TARGET_SCREEN_HEIGHT := 800

PRODUCT_PACKAGES += \
    android.hardware.audio@2.0-impl \
    android.hardware.audio.effect@2.0-impl \
    android.hardware.camera.provider@2.4-impl \
    android.hardware.graphics.allocator@2.0-impl \
    android.hardware.graphics.composer@2.1-impl \
    android.hardware.graphics.mapper@2.0-impl \
    android.hardware.keymaster@3.0-impl \
    android.hardware.light@2.0-impl \
    android.hardware.sensors@1.0-impl \
    android.hardware.configstore@1.0-service \
    android.hardware.gnss@1.0-impl \
    android.hardware.gnss@1.0-service \
    audio.primary.rib \
    camera.rib \
    Camera2 \
    gps.rib \
    rib-gps \
    gralloc.rib \
    hwcomposer.rib \
    lights.rib \
    sensors.rib \
    rib-sensors \
    rib-mic \
    libgenlock \
    LatinIME \
    Recorder \
    wpa_supplicant \
    wpa_supplicant.conf \
    wificond

PRODUCT_COPY_FILES += \
    device/palm/rib/audio_policy.conf:system/etc/audio_policy.conf \
    device/palm/rib/handheld.xml:system/etc/permissions/handheld.xml \
    device/palm/rib/media_profiles.xml:system/etc/media_profiles.xml \
    frameworks/native/data/etc/android.hardware.wifi.xml:system/etc/permissions/android.hardware.wifi.xml \
    frameworks/native/data/etc/android.hardware.sensor.accelerometer.xml:system/etc/permissions/android.hardware.sensor.accelerometer.xml \
    frameworks/native/data/etc/android.hardware.sensor.compass.xml:system/etc/permissions/android.hardware.sensor.compass.xml \
    frameworks/native/data/etc/android.hardware.sensor.light.xml:system/etc/permissions/android.hardware.sensor.light.xml \
    frameworks/native/data/etc/android.hardware.sensor.proximity.xml:system/etc/permissions/android.hardware.sensor.proximity.xml \
    frameworks/native/data/etc/android.hardware.touchscreen.multitouch.distinct.xml:system/etc/permissions/android.hardware.touchscreen.multitouch.distinct.xml

PRODUCT_PROPERTY_OVERRIDES += \
    ro.opengles.version=131072 \
    ro.sf.lcd_density=240 \
    wifi.interface=wlan0 \
    ro.radio.noril=yes \
    qemu.hw.mainkeys=0 \
    persist.sys.timezone=Europe/Berlin \
    dalvik.vm.heapstartsize=5m \
    dalvik.vm.heapgrowthlimit=64m \
    dalvik.vm.heapsize=128m \
    dalvik.vm.heaptargetutilization=0.75 \
    dalvik.vm.heapminfree=512k \
    dalvik.vm.heapmaxfree=2m \
    debug.sf.nobootanimation=1 \
    persist.sys.sdcardfs=force_off

# Everything with a window is compiled completely, the rest only prepared.
PRODUCT_DEXPREOPT_SPEED_APPS += SystemUI Trebuchet Settings LatinIME \
    Calendar Contacts Dialer DeskClock DocumentsUI Eleven Email ExactCalculator \
    Gallery2 Jelly Recorder webview Camera2 MediaProvider ContactsProvider \
    PackageInstaller TeleService Telecom

# Sounds of keys, lock, camera and battery.
PRODUCT_COPY_FILES += $(foreach s,Dock Undock Effect_Tick KeypressDelete KeypressInvalid KeypressReturn KeypressSpacebar KeypressStandard Lock Unlock LowBattery Trusted VideoRecord VideoStop camera_click camera_focus,\
    frameworks/base/data/sounds/effects/ogg/$(s).ogg:system/media/audio/ui/$(s).ogg)

# The tones LineageOS chooses at first, which are not part of it here.
PRODUCT_COPY_FILES += \
    frameworks/base/data/sounds/alarms/ogg/Hassium.ogg:system/media/audio/alarms/Hassium.ogg \
    frameworks/base/data/sounds/notifications/ogg/Argon.ogg:system/media/audio/notifications/Argon.ogg \
    frameworks/base/data/sounds/ringtones/ogg/Orion.ogg:system/media/audio/ringtones/Orion.ogg
