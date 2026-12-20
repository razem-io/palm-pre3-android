LOCAL_PATH := $(call my-dir)
include $(CLEAR_VARS)
LOCAL_MODULE := sensors.rib
LOCAL_MODULE_RELATIVE_PATH := hw
LOCAL_SRC_FILES := sensors.c
LOCAL_SHARED_LIBRARIES := liblog libcutils
LOCAL_HEADER_LIBRARIES := libhardware_headers
LOCAL_CFLAGS := -Wall -Werror -Wno-unused-parameter
include $(BUILD_SHARED_LIBRARY)

# Shows the values without Android, and which chips answer on the bus.
include $(CLEAR_VARS)
LOCAL_MODULE := rib-sensors
LOCAL_SRC_FILES := sensors.c
LOCAL_SHARED_LIBRARIES := liblog libcutils
LOCAL_HEADER_LIBRARIES := libhardware_headers
LOCAL_CFLAGS := -Wall -Werror -Wno-unused-parameter -DRIB_TOOL
include $(BUILD_EXECUTABLE)
