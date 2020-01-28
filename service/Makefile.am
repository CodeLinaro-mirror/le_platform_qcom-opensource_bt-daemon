AM_CPPFLAGS = -g \
            -D_GNU_SOURCE \
            -std=c++11

AM_CFLAGS = -Wall \
            -Wextra \
            -Wundef \
            -Wstrict-prototypes \
            -Wno-trigraphs \
            -std=c++11

if USE_BT_OBEX
AM_CFLAGS += -DOI_CPU_TYPE=19
endif
ACLOCAL_AMFLAGS = -I m4

AM_CPPFLAGS += -I${WORKSPACE}/vendor/qcom/opensource/bt-daemon \
               -I${WORKSPACE}/vendor/qcom/opensource/bt-daemon/extension/main \
               -I${WORKSPACE}/hardware/libhardware/include \
               -I${WORKSPACE}/vendor/qcom/opensource/bluetooth/hal/include \
               -I${WORKSPACE}/vendor/qcom/opensource/bluetooth_ext/vhal/include \
               -I${WORKSPACE}/vendor/qcom/opensource/system/bt \
               -I${WORKSPACE}/vendor/qcom/opensource/system/bt/include \
               -I${WORKSPACE}/vendor/qcom/opensource/system/bt/types \
               -I${WORKSPACE}/mcm-api/api

cpp_sources = \
            A2dpSinkService.cpp \
            A2dpSinkServiceSplit.cpp \
            A2dpSinkServiceNonSplit.cpp \
            A2dpSourceService.cpp \
            A2dpSourceServiceSplit.cpp \
            A2dpSourceServiceNonSplit.cpp \
            Adapter.cpp \
            Agent.cpp \
            AvrcpCTService.cpp \
            AvrcpTGService.cpp \
            BtDaemon.cpp \
            Device.cpp \
            HidService.cpp \
            MediaManager.cpp \
            MediaPlayer.cpp \
            MediaTransport.cpp \
            MediaTransportNonSplit.cpp \
            MediaTransportNonSplitSink.cpp \
            MediaTransportNonSplitSource.cpp \
            MediaTransportSplit.cpp \
            MediaTransportSplitSink.cpp \
            MediaTransportSplitSource.cpp \
            ProfileService.cpp


requiredlibs = -lpthread -lm -ldl -lrt -lbtvendorhal -lbttypes -lsystemdq -llog -lchrome

btdaemon_CFLAGS = $(AM_CFLAGS) @SYSTEMD_CFLAGS@
btdaemon_CPPFLAGS = $(AM_CPPFLAGS) @SYSTEMD_CFLAGS@
btdaemon_LDFLAGS = ../extension/libbtdaemonext.la $(requiredlibs)

AM_LDFLAGS = $(LDFLAFGS)

bin_PROGRAMS = btdaemon
btdaemon_CC = @CC@
btdaemon_SOURCES = $(cpp_sources)
pkgconfigdir = $(libdir)/pkgconfig
