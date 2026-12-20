LOCAL_PATH := $(call my-dir)
include $(CLEAR_VARS)
LOCAL_MODULE := gps.rib
LOCAL_MODULE_RELATIVE_PATH := hw
LOCAL_SRC_FILES := gps.c
LOCAL_SHARED_LIBRARIES := liblog
LOCAL_HEADER_LIBRARIES := libhardware_headers
LOCAL_CFLAGS := -Wall -Werror -Wno-unused-parameter
include $(BUILD_SHARED_LIBRARY)

# Searches without Android and shows the satellites.
include $(CLEAR_VARS)
LOCAL_MODULE := rib-gps
LOCAL_SRC_FILES := gps.c
LOCAL_SHARED_LIBRARIES := liblog
LOCAL_HEADER_LIBRARIES := libhardware_headers
LOCAL_CFLAGS := -Wall -Werror -Wno-unused-parameter -DRIB_TOOL
include $(BUILD_EXECUTABLE)
