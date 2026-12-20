LOCAL_PATH := $(call my-dir)
include $(CLEAR_VARS)
LOCAL_MODULE := hwcomposer.rib
LOCAL_MODULE_RELATIVE_PATH := hw
LOCAL_SRC_FILES := hwcomposer.cpp
LOCAL_SHARED_LIBRARIES := liblog libhardware libsync
LOCAL_HEADER_LIBRARIES := libhardware_headers
LOCAL_CFLAGS := -Wall -Werror -Wno-unused-parameter -DLOG_TAG=\"hwcomposer\"
include $(BUILD_SHARED_LIBRARY)
