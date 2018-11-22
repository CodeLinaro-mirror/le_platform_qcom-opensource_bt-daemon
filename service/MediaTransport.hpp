/*
Copyright (c) 2017-2018, The Linux Foundation. All rights reserved.

Redistribution and use in source and binary forms, with or without
modification, are permitted provided that the following conditions are
met:
    * Redistributions of source code must retain the above copyright
      notice, this list of conditions and the following disclaimer.
    * Redistributions in binary form must reproduce the above
      copyright notice, this list of conditions and the following
      disclaimer in the documentation and/or other materials provided
      with the distribution.
    * Neither the name of The Linux Foundation nor the names of its
      contributors may be used to endorse or promote products derived
      from this software without specific prior written permission.

THIS SOFTWARE IS PROVIDED "AS IS" AND ANY EXPRESS OR IMPLIED
WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES OF
MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NON-INFRINGEMENT
ARE DISCLAIMED.  IN NO EVENT SHALL THE COPYRIGHT OWNER OR CONTRIBUTORS
BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR
BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY,
WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE
OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN
IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
*/

#ifndef MEDIATRANSPORT_HPP
#define MEDIATRANSPORT_HPP

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/eventfd.h>
#include <sys/poll.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>

#include <hardware/bluetooth.h>
#include <hardware/bt_av.h>
#include <hardware/bt_av_vendor.h>
#include <hardware/bt_sock.h>
#include <hardware/vendor.h>
#include <systemd/sd-bus.h>
#include <systemd/sd-event.h>

#include <list>
#include <string>
#include <vector>

#include "Adapter.hpp"
#include "Error.hpp"
#include "ProfileService.hpp"

/**
 * @file MediaManager.hpp
 * @brief Adapter header file
 */

typedef struct {
  uint8_t *buffer;
  uint32_t size;
  uint16_t codec;
} TransportBuffer;

class A2dpProfileService;

class MediaTransport {
 public:
  enum class State { KIdle, KPending, KActive };

 private:
  // Reference to Device using the transport
  Device *m_device;
  // Reference to Service using the transport
  A2dpProfileService *m_service;

  // codec
  uint16_t m_codec;
  uint16_t m_delay;
  // Transport details
  // Transport object
  std::string m_path;
  // Transport codec configuration
  std::vector<uint8_t> m_configuration;
  // Transport file descriptor
  int m_fd;
  // Transport input mtu
  uint16_t m_imtu;
  // Transport output mtu
  uint16_t m_omtu;
  // Read/write timer
  uint64_t m_timerDuration;
  // Transport state
  State m_state;
  // Pair of socket descriptors for this transport
  int m_transportFd[2];
  // Fd to poll if this transport is stopped.
  int m_stopFd;
  // Fds to poll
  struct pollfd m_pollFds[2];
  // Data timer used by transport
  sd_event_source *m_dataTimer;
  // Transaction Buffer details
  std::vector<uint8_t> m_buffer;
  pthread_mutex_t m_processDataMutex;

  sd_bus_slot *m_sdbusSlot;

  uint32_t calculateBufferSize();
  void processData();

  void updateConfigurationData(const btav_codec_config_t &codec_config);
  bool mediaTransportInit();

  static const char *to_string(State state);
  void updateTransportStateOnInterface(State state);

 public:
  MediaTransport(Device *pDevice, A2dpProfileService *pService, uint16_t codec);
  ~MediaTransport();

  // Gets the transport path of the object
  // Returns path of the transport
  std::string getTransportPath();
  void startMediaTransport(void);
  void stopMediaTransport(void);

  // Returns state of transport state, readOnly for other objects
  // Tells if the transport is acquired or not
  State getTransportState();

  // Returns profile UUID for which this transport has been setup
  std::string getUUID() const;

  uint16_t getCodec() const { return m_codec; }
  uint64_t getTimerDuration() const { return m_timerDuration; }

  // Set size of a2dpSrc buffer based on Fluoride callback info
  // TODO: Review input and output mtu approach for both a2dp roles
  void SetSrcMTU(uint16_t mtu) {
    m_buffer.resize(mtu);
    m_imtu = mtu;
    m_omtu = mtu;
  }

  // Initializes the Media Transport Interface on Dbus
  bool mediaTransportInit(const btav_codec_config_t &codecConfig);
  bool mediaTransportInit(const btav_a2dp_codec_config_t &a2dp_codec_config);

  static int sd_dataTimerExpiry(sd_event_source *s, uint64_t usec,
                                void *userdata);
  void startDataTimer();
  void stopDataTimer();

  void volumeChanged();

  static int sd_acquire(sd_bus_message *m, void *userdata,
                        sd_bus_error *ret_error);
  static int sd_try_acquire(sd_bus_message *m, void *userdata,
                            sd_bus_error *ret_error);
  static int sd_release(sd_bus_message *m, void *userdata,
                        sd_bus_error *ret_error);

  static int sd_get_device(sd_bus *bus, const char *path, const char *interface,
                           const char *property, sd_bus_message *reply,
                           void *userdata, sd_bus_error *ret_error);
  static int sd_get_uuid(sd_bus *bus, const char *path, const char *interface,
                         const char *property, sd_bus_message *reply,
                         void *userdata, sd_bus_error *ret_error);
  static int sd_get_codec(sd_bus *bus, const char *path, const char *interface,
                          const char *property, sd_bus_message *reply,
                          void *userdata, sd_bus_error *ret_error);
  static int sd_get_configuration(sd_bus *bus, const char *path,
                                  const char *interface, const char *property,
                                  sd_bus_message *reply, void *userdata,
                                  sd_bus_error *ret_error);
  static int sd_get_state(sd_bus *bus, const char *path, const char *interface,
                          const char *property, sd_bus_message *reply,
                          void *userdata, sd_bus_error *ret_error);
  static int sd_get_delay(sd_bus *bus, const char *path, const char *interface,
                          const char *property, sd_bus_message *reply,
                          void *userdata, sd_bus_error *ret_error);
  static int sd_set_delay(sd_bus *bus, const char *path, const char *interface,
                          const char *property, sd_bus_message *value,
                          void *userdata, sd_bus_error *ret_error);
  static int sd_get_volume(sd_bus *bus, const char *path, const char *interface,
                           const char *property, sd_bus_message *reply,
                           void *userdata, sd_bus_error *ret_error);
  static int sd_set_volume(sd_bus *bus, const char *path, const char *interface,
                           const char *property, sd_bus_message *value,
                           void *userdata, sd_bus_error *ret_error);
  void mediaTransportDeInit();
  void triggerTransportRelease();
};

#endif  // MEDIATRANSPORT_HPP
