AM_CPPFLAGS = -O2 \
              -D_GNU_SOURCE \
              -std=c++11

AM_CPPFLAGS += -I${WORKSPACE}/vendor/qcom/opensource/bt-daemon \
               -I${WORKSPACE}/hardware/libhardware/include \
               -I${WORKSPACE}/vendor/qcom/opensource/bluetooth/hal/include \
               -I${WORKSPACE}/vendor/qcom/opensource/bluetooth_ext/vhal/include \
               -I${WORKSPACE}/vendor/qcom/opensource/system/bt \
               -I${WORKSPACE}/vendor/qcom/opensource/system/bt/include \
               -I${WORKSPACE}/vendor/qcom/opensource/system/bt/types \
               -I${WORKSPACE}/mcm-api/api \
               -I${WORKSPACE}/qcom-opensource/bt/bt-app-ipc/gatt/native/include \
               -I${WORKSPACE}/qcom-opensource/bt/bt-app-ipc/utils/include \
               -I${WORKSPACE}/vendor/qcom/opensource/bt-daemon/service \
               -I${WORKSPACE}/vendor/qcom/opensource/bt-daemon/extension/gatt/include \
               -I${WORKSPACE}/vendor/qcom/opensource/bt-daemon/extension/hfp_ag/include \
                @SYSTEMD_CFLAGS@

cpp_sources = \
        main/ipcs_main.cpp \
        gatt/src/GattNativeInterfaceV2_a.cpp \
        hfp_ag/src/hfpag_interface_a.cpp \
        ${WORKSPACE}/qcom-opensource/bt/bt-app-ipc/utils/src/uuid.cc

library_includedir = $(pkgincludedir)
lib_LTLIBRARIES = libbtdaemonext.la
libbtdaemonext_la_CC = @CC@
libbtdaemonext_la_SOURCES = $(cpp_sources)
libbtdaemonext_la_CPPFLAGS = $(AM_CPPFLAGS)
libbtdaemonext_la_LDFLAGS = $(AM_LDFLAGS) -static -lpthread -lm -ldl -lrt
