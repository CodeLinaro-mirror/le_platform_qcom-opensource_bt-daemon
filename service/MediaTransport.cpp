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

#include "MediaTransport.hpp"

#include <errno.h>

#include <iomanip>
#include <sstream>

#include "A2dpSinkService.hpp"
#include "A2dpSourceService.hpp"
//#include "AvrcpCTService.hpp"
#include "Common.hpp"
#include "MediaManager.hpp"
#include "Sdbus.hpp"

#define LOGTAG "MEDIA_TRANSPORT "
#define MEDIA_TRANSPORT_INTERFACE "org.bluez.MediaTransport1"

#define SOCKET_DESCRIPTOR_SERVICE (0)
#define SOCKET_DESCRIPTOR_APP (1)

#define STOP_FD (0)
#define SERVICE_FD (1)

// IMTU and OMTU are not significant, but, are required as part of protocol
// TODO: Is that true for a2dpSrc role?
#define A2DP_STREAM_IMTU (7065)
#define A2DP_STREAM_OMTU (100)

// In Milli seconds
// Fetch/Push data from Fluoride stack every DATA_X_TIMER_DURATION us
#define DATA_SINK_TIMER_DURATION (35 * 1000ull)  // 35ms
#define DATA_SOURCE_TIMER_DURATION (20 * 1000ull)  // 20ms

#define DATA_TIMER_PRECISION (2 * 1000ull)  // 2ms

// Iterative index for each transport fd
static int fdIndex = 0;

MediaTransport::MediaTransport(Device *pDevice, A2dpProfileService *pService,
                               uint16_t codec)
    : m_device(pDevice),
      m_service(pService),
      m_codec(codec),
      m_delay(0),
      m_fd(-1),
      m_imtu(0),
      m_omtu(0),
      m_timerDuration(0),
      m_state(State::KIdle),
      m_transportFd{-1, -1},
      m_stopFd(-1),
      m_pollFds{-1, -1},
      m_dataTimer(nullptr),
      m_sdbusSlot(nullptr) {
  ADK_LOG_NOTICE(LOGTAG "%s\n", __func__);
  pthread_mutex_init(&m_processDataMutex, nullptr);
}

// Destructor
MediaTransport::~MediaTransport() {
  ADK_LOG_NOTICE(LOGTAG "%s\n", __func__);
  if (m_dataTimer) {
    sd_event_source_unref(m_dataTimer);
    m_dataTimer = nullptr;
  }

  stopMediaTransport();

  mediaTransportDeInit();

  pthread_mutex_destroy(&m_processDataMutex);
}

// Member Functions
void MediaTransport::processData() {
  // TODO: adjust mutexed section to read or write
  if (pthread_mutex_trylock(&m_processDataMutex)) {
    ADK_LOG_ERROR(LOGTAG "  -->%s Waiting for write to complete\n", __func__);
    return;
  }
  // Controls the piggybacked read/write
  uint32_t nBytesToWrite = 0;

  for (;;) {
    int rv = poll(m_pollFds, 2, 10);
    if (rv < 0) {
      ADK_LOG_NOTICE(LOGTAG "  %s: Error Occured in Poll: %d - %s\n", __func__,
                     -rv, strerror(-rv));
      break;
    }

    // Process poll events
    // Case 1: Check if Transport Stop is signalled
    if (m_pollFds[STOP_FD].revents & POLLIN) {
      ADK_LOG_NOTICE(LOGTAG
                     "  %s: Sink Transport Stop signalled, abort write\n",
                     __func__);
      // Make sure eventfd is reset (read from it) so this event doesn't
      // re-trigger next time the loop starts up
      eventfd_t event;
      if (eventfd_read(m_stopFd, &event) < 0) {
        ADK_LOG_WARNING(LOGTAG "  %s: Unable to read from eventfd: %s\n",
                        __func__, strerror(errno));
      }
      break;
    } else if (m_pollFds[STOP_FD].revents) {
      // Some poll error occurred, exit cleanly in any case
      ADK_LOG_WARNING("  %s: Poll error on eventfd: %d",
                      m_pollFds[STOP_FD].revents);
      break;
    }

    // Case 2: Check if the poll is signalled
    if (m_service->m_srvUUID == A2DPSinkService::LOCAL_UUID) {
      // case for Writing (Sink)
      if (!(m_pollFds[SERVICE_FD].revents & POLLOUT)) {
        ADK_LOG_INFO(LOGTAG "  %s: App endpoint not ready for writing\n", __func__);
        // exit loop, application socket is not ready for writing\n",
        break;
      }

      TransportBuffer transportBuffer;
      // TODO: There is something not quite right here with a new
      // TransportBuffer being created but still calculating nBytesToWrite -=
      // nBytesWritten at the end of this block to write into socket until
      // transportBuffer is empty...

      // Get Data from Service
      if (nBytesToWrite == 0) {
        transportBuffer.buffer = m_buffer.data();
        transportBuffer.size = m_buffer.size();
        transportBuffer.codec = m_codec;
        if (m_service->serviceProcessData(&transportBuffer) >= 0) {
          // Post serviceProcessData, get num of bytes to write
          nBytesToWrite = transportBuffer.size;
        }

        if (nBytesToWrite == 0) {
          // Buffer now empty, exit the loop
          break;
        }
      }

      // Proceed Write
      uint32_t nBytesWritten =
          write(m_pollFds[SERVICE_FD].fd, (void *)transportBuffer.buffer,
                nBytesToWrite);
      if (nBytesWritten < 0) {
        bt_bdaddr_t bdAddr = m_device->getDeviceAddr();
        ADK_LOG_NOTICE(LOGTAG "  %s: Error Writing to FD %d Bytes\n", __func__,
                       nBytesWritten);
        // Disconnect A2DP as the endpoint is unable to consume
        m_service->disconnect(&bdAddr);
        break;
      }

      // Continuing write
      transportBuffer.buffer += nBytesWritten;
      nBytesToWrite -= nBytesWritten;
    } else {
      // case for Reading (Source)
      if (!(m_pollFds[SERVICE_FD].revents & POLLIN)) {
        ADK_LOG_INFO(LOGTAG "  %s: App endpoint not ready for reading\n", __func__);
        // exit loop, application socket is not ready for reading\n",
        break;
      }

      TransportBuffer transportBuffer;
      transportBuffer.buffer = m_buffer.data();
      transportBuffer.size = m_buffer.size();
      transportBuffer.codec = m_codec;

      // Proceed to Read from FD
      uint32_t nBytesRead =
          read(m_pollFds[SERVICE_FD].fd, (void *)transportBuffer.buffer,
               transportBuffer.size);

      // TODO: review line below
      // if (errno == EINTR) continue;
      if (nBytesRead <= 0) {
        bt_bdaddr_t bdAddr = m_device->getDeviceAddr();
        ADK_LOG_NOTICE(LOGTAG "  %s: Error Reading from FD %d Bytes\n",
                       __func__, nBytesRead);
        // Disconnect A2DP as the endpoint is unable to provide
        m_service->disconnect(&bdAddr);
        break;
      }

      // Feed Data to Service
      if (nBytesRead > 0) {
        int ret = m_service->serviceProcessData(&transportBuffer);
        // TODO: Remove this log message as it will generate a lot of output on
        // a running system even under normal operation. Keep for now for debug.
        ADK_LOG_DEBUG(
            LOGTAG " -- ret from  btav_send_encoded_data_vendor: %d\n", ret);
      }
    }
  }

  pthread_mutex_unlock(&m_processDataMutex);
}

int MediaTransport::sd_dataTimerExpiry(sd_event_source *s, uint64_t usec,
                                       void *userdata) {
  // Get the object
  MediaTransport *pTransport = static_cast<MediaTransport *>(userdata);
  pTransport->processData();

  sd_event_source_set_time(s, usec + pTransport->getTimerDuration());  // periodic timer

  return 0;
}

// Starts the data fetch timer
void MediaTransport::startDataTimer() {
  ADK_LOG_NOTICE(LOGTAG " --%s %d\n", __func__, m_timerDuration);

  if (!m_dataTimer) {
    int res = sd_event_add_time(g_eventLoop, &m_dataTimer, CLOCK_MONOTONIC,
                                get_timer_delay(m_timerDuration),
                                DATA_TIMER_PRECISION,
                                MediaTransport::sd_dataTimerExpiry, this);
    if (res < 0) {
      ADK_LOG_WARNING(LOGTAG "Failed to start timer: %d - %s\n", -res,
                      strerror(-res));
      return;
    }
    res = sd_event_source_set_enabled(m_dataTimer, SD_EVENT_ON);
    if (res < 0) {
      ADK_LOG_WARNING(LOGTAG "Failed to make timer periodic: %d - %s\n", -res,
                      strerror(-res));
      return;
    }
  }
}

void MediaTransport::stopDataTimer() {
  ADK_LOG_NOTICE(LOGTAG " -->%s\n", __func__);
  if (m_dataTimer) {
    sd_event_source_unref(m_dataTimer);
    m_dataTimer = nullptr;
  } else {
    ADK_LOG_NOTICE(LOGTAG " %s Data timer is absent\n", __func__);
  }
  ADK_LOG_NOTICE(LOGTAG " <--%s\n", __func__);
}

// This function sends the transport state to orbplayer
void MediaTransport::updateTransportStateOnInterface(State state) {
  ADK_LOG_NOTICE(LOGTAG " --%s: state %d\n", __func__, state);
  m_state = state;
  int res = sd_bus_emit_properties_changed(
      g_sdbus, m_path.c_str(), MEDIA_TRANSPORT_INTERFACE, "State", nullptr);
  if (res < 0) {
    ADK_LOG_ERROR(LOGTAG " Emit failed (%s): %d - %s\n", m_path.c_str(), -res,
                  strerror(-res));
    return;
  }
}

void MediaTransport::volumeChanged() {
  ADK_LOG_NOTICE(LOGTAG " --%s\n", __func__);
  int res = sd_bus_emit_properties_changed(
      g_sdbus, m_path.c_str(), MEDIA_TRANSPORT_INTERFACE, "Volume", nullptr);
  if (res < 0) {
    ADK_LOG_ERROR(LOGTAG " Emit failed (%s): %d - %s\n", m_path.c_str(), -res,
                  strerror(-res));
    return;
  }
}

int MediaTransport::sd_acquire(sd_bus_message *m, void *userdata,
                               sd_bus_error *ret_error) {
  ADK_LOG_NOTICE(LOGTAG " -->%s\n", __func__);

  MediaTransport *pTransport = static_cast<MediaTransport *>(userdata);

  // Check if the transport is already acquired, raise an error accordingly
  if (State::KActive == pTransport->m_state) {
    return bt_error_not_available(ret_error);
  }

  ADK_LOG_NOTICE(LOGTAG " --%s - m_imtu: %d, m_omtu: %d\n", __func__,
                 pTransport->m_imtu, pTransport->m_omtu);
  int res = sd_bus_reply_method_return(
      m,
      TYPE_TO_STR(SD_BUS_TYPE_UNIX_FD, SD_BUS_TYPE_UINT16, SD_BUS_TYPE_UINT16),
      pTransport->m_transportFd[SOCKET_DESCRIPTOR_APP], pTransport->m_imtu,
      pTransport->m_omtu);
  if (!res) {
    ADK_LOG_ERROR(LOGTAG " Reply failed: %d - %s\n", -res, strerror(-res));
    return -1;
  }
  pTransport->updateTransportStateOnInterface(State::KActive);

  if (!pTransport->m_dataTimer) {
    pTransport->startDataTimer();
  }

  ADK_LOG_NOTICE(LOGTAG " <--%s\n", __func__);
  return 0;
}

void MediaTransport::startMediaTransport() {
  ADK_LOG_NOTICE(LOGTAG " --%s\n", __func__);
  updateTransportStateOnInterface(State::KPending);

  // Prepare the pollfd events to be monitored
  m_pollFds[SERVICE_FD].fd = m_transportFd[SOCKET_DESCRIPTOR_SERVICE];
  if (m_service->m_srvUUID == A2DPSinkService::LOCAL_UUID) {
    m_pollFds[SERVICE_FD].events = POLLOUT;
  } else {
    m_pollFds[SERVICE_FD].events = POLLIN;
  }

  // FD to detect intermittent transport stop
  m_pollFds[STOP_FD].fd = m_stopFd;
  m_pollFds[STOP_FD].events = POLLIN;

  startDataTimer();
}

void MediaTransport::stopMediaTransport(void) {
  ADK_LOG_NOTICE(LOGTAG " --%s\n", __func__);
  updateTransportStateOnInterface(State::KIdle);
  // Signal pending service data thread about transport stop
  if (eventfd_write(m_stopFd, 1ULL) == -1) {
    ADK_LOG_ERROR("%s unable to write to eventFd: %s", __func__,
                  strerror(errno));
  }
  stopDataTimer();
}

int MediaTransport::sd_try_acquire(sd_bus_message *m, void *userdata,
                                   sd_bus_error *ret_error) {
  ADK_LOG_NOTICE(LOGTAG " -->%s\n", __func__);

  MediaTransport *pTransport = static_cast<MediaTransport *>(userdata);

  // Check if the transport is already acquired, raise an error accordingly
  if (pTransport->m_state != State::KPending) {
    return bt_error_not_available(ret_error);
  }

  return sd_acquire(m, userdata, ret_error);
}

int MediaTransport::sd_release(sd_bus_message *m, void *userdata,
                               sd_bus_error *ret_error) {
  MediaTransport *pTransport = static_cast<MediaTransport *>(userdata);
  ADK_LOG_NOTICE(LOGTAG " -->%s\n", __func__);

  // free the timer
  if (pTransport->m_dataTimer) {
    sd_event_source_unref(pTransport->m_dataTimer);
    pTransport->m_dataTimer = nullptr;
  }
  pTransport->updateTransportStateOnInterface(State::KIdle);
  return sd_bus_reply_method_return(m, nullptr);
}

int MediaTransport::sd_get_device(sd_bus *bus, const char *path,
                                  const char *interface, const char *property,
                                  sd_bus_message *reply, void *userdata,
                                  sd_bus_error *ret_error) {
  MediaTransport *pTransport = static_cast<MediaTransport *>(userdata);
  return sd_bus_message_append_basic(
      reply, SD_BUS_TYPE_OBJECT_PATH,
      pTransport->m_device->getDeviceObjectPath().c_str());
}

int MediaTransport::sd_get_uuid(sd_bus *bus, const char *path,
                                const char *interface, const char *property,
                                sd_bus_message *reply, void *userdata,
                                sd_bus_error *ret_error) {
  MediaTransport *pTransport = static_cast<MediaTransport *>(userdata);
  return sd_bus_message_append_basic(reply, SD_BUS_TYPE_STRING,
                                     pTransport->m_service->m_srvUUID.c_str());
}

int MediaTransport::sd_get_codec(sd_bus *bus, const char *path,
                                 const char *interface, const char *property,
                                 sd_bus_message *reply, void *userdata,
                                 sd_bus_error *ret_error) {
  MediaTransport *pTransport = static_cast<MediaTransport *>(userdata);
  uint8_t codec = pTransport->m_codec;
  return sd_bus_message_append_basic(reply, SD_BUS_TYPE_BYTE, &codec);
}

int MediaTransport::sd_get_configuration(sd_bus *bus, const char *path,
                                         const char *interface,
                                         const char *property,
                                         sd_bus_message *reply, void *userdata,
                                         sd_bus_error *ret_error) {
  MediaTransport *pTransport = static_cast<MediaTransport *>(userdata);

  std::ostringstream log;
  for (size_t i = 0;
       i < std::min(((size_t)16), pTransport->m_configuration.size()); i++) {
    log << " " << std::hex << std::setw(2) << std::setfill('0')
        << (uint32_t)(pTransport->m_configuration[i]);
  }
  ADK_LOG_DEBUG(LOGTAG "GetConfiguration: [%u] - %s\n",
                pTransport->m_configuration.size(), log.str().c_str());

  return sd_bus_message_append_array(
      reply, SD_BUS_TYPE_BYTE, pTransport->m_configuration.data(),
      pTransport->m_configuration.size() *
          sizeof(decltype(pTransport->m_configuration)::value_type));
}

int MediaTransport::sd_get_state(sd_bus *bus, const char *path,
                                 const char *interface, const char *property,
                                 sd_bus_message *reply, void *userdata,
                                 sd_bus_error *ret_error) {
  MediaTransport *pTransport = static_cast<MediaTransport *>(userdata);
  const char *state = MediaTransport::to_string(pTransport->m_state);
  return sd_bus_message_append_basic(reply, SD_BUS_TYPE_STRING, state);
}

int MediaTransport::sd_get_delay(sd_bus *bus, const char *path,
                                 const char *interface, const char *property,
                                 sd_bus_message *reply, void *userdata,
                                 sd_bus_error *ret_error) {
  MediaTransport *pTransport = static_cast<MediaTransport *>(userdata);
  return sd_bus_message_append(reply, TYPE_TO_STR(SD_BUS_TYPE_UINT16),
                               pTransport->m_delay);
}

int MediaTransport::sd_set_delay(sd_bus *bus, const char *path,
                                 const char *interface, const char *property,
                                 sd_bus_message *value, void *userdata,
                                 sd_bus_error *ret_error) {
  MediaTransport *pTransport = static_cast<MediaTransport *>(userdata);

  if (pTransport->m_state == State::KActive) {
    return bt_error_not_available(ret_error);
  }

  // TODO: check that the sender is the current transport's acquirer

  int res = sd_bus_message_read_basic(value, SD_BUS_TYPE_UINT16,
                                      &pTransport->m_delay);
  if (res < 0) {
    return bt_error_invalid_args(ret_error);
  }

  if (pTransport->m_service->m_srvUUID == A2DPSinkService::LOCAL_UUID) {
    A2DPSinkService *sink =
        dynamic_cast<A2DPSinkService *>(pTransport->m_service);
    if (sink) {
      sink->updateDelay(pTransport->m_delay);
    }

    int res =
        sd_bus_emit_properties_changed(bus, path, interface, property, nullptr);
    if (res < 0) {
      ADK_LOG_ERROR(LOGTAG " Emit failed (%s): %d - %s\n", path, -res,
                    strerror(-res));
    }
    return 0;
  } else {
    // This setting does not seem to be applicable for a2dpsrc case
    return bt_error_not_available(ret_error);
  }
}

int MediaTransport::sd_get_volume(sd_bus *bus, const char *path,
                                  const char *interface, const char *property,
                                  sd_bus_message *reply, void *userdata,
                                  sd_bus_error *ret_error) {
  MediaTransport *pTransport = static_cast<MediaTransport *>(userdata);
  return sd_bus_message_append(reply, TYPE_TO_STR(SD_BUS_TYPE_UINT16),
                               pTransport->m_device->getVolume());
}

int MediaTransport::sd_set_volume(sd_bus *bus, const char *path,
                                  const char *interface, const char *property,
                                  sd_bus_message *value, void *userdata,
                                  sd_bus_error *ret_error) {
  MediaTransport *pTransport = static_cast<MediaTransport *>(userdata);
  uint16_t volume;

  int res = sd_bus_message_read_basic(value, SD_BUS_TYPE_UINT16, &volume);
  if (res < 0) {
    return bt_error_invalid_args(ret_error);
  }

  if (volume > 127) {
    return bt_error_invalid_args(ret_error);
  }
  pTransport->m_device->setVolumeFromPlayer(volume);

  // Do Nothing with the volume TBD
  res = sd_bus_emit_properties_changed(bus, path, interface, property, nullptr);
  if (res < 0) {
    ADK_LOG_ERROR(LOGTAG " Emit failed (%s - %s - %s): %d - %s\n", path,
                  interface, property, -res, strerror(-res));
  }
  return 0;
}

void MediaTransport::updateConfigurationData(
    const btav_codec_config_t &codec_config) {
  switch (m_codec) {
    case A2DP_SINK_AUDIO_CODEC_PCM:
      // This is likely SBC with the A2DP_SINK_ENABLE_SBC_DECODING flag set in
      // Fluoride to use its own internal decoder (which then outputs PCM)
    case A2DP_SINK_AUDIO_CODEC_SBC:
      // Append 4 bytes of configuration details
      m_configuration.resize(4);
      // The following assume that the value can nicely be packed,
      // e.g samp_freq in bits [4-7], ch_mod in bits [0-3]
      m_configuration[0] =
          codec_config.sbc_config.samp_freq | codec_config.sbc_config.ch_mode;
      m_configuration[1] = codec_config.sbc_config.block_len |
                           codec_config.sbc_config.num_subbands |
                           codec_config.sbc_config.alloc_mthd;
      m_configuration[2] = codec_config.sbc_config.min_bitpool;
      m_configuration[3] = codec_config.sbc_config.max_bitpool;
      ADK_LOG_NOTICE(LOGTAG " %s: [%02x %02x %02x %02x]\n", __func__,
                     m_configuration[0], m_configuration[1], m_configuration[2],
                     m_configuration[3]);
      break;

    case A2DP_SINK_AUDIO_CODEC_MP3:
      // Append 4 bytes of configuration details
      m_configuration.resize(4);
      m_configuration[0] = codec_config.mp3_config.layer |
                           codec_config.mp3_config.crc |
                           codec_config.mp3_config.channel_count;
      m_configuration[1] =
          codec_config.mp3_config.mpf | codec_config.mp3_config.sampling_freq;
      m_configuration[2] = codec_config.mp3_config.vbr |
                           ((codec_config.mp3_config.bit_rate >> 8) & 0x7f);
      m_configuration[3] = ((codec_config.mp3_config.bit_rate) & 0xff);
      ADK_LOG_NOTICE(LOGTAG " %s: [%02x %02x %02x %02x]\n", __func__,
                     m_configuration[0], m_configuration[1], m_configuration[2],
                     m_configuration[3]);
      break;

    case A2DP_SINK_AUDIO_CODEC_AAC:
      // Append 6 bytes of configuration details
      m_configuration.resize(6);
      m_configuration[0] = codec_config.aac_config.obj_type;
      m_configuration[1] =
          ((codec_config.aac_config.sampling_freq >> 8) & 0xff);
      m_configuration[2] = ((codec_config.aac_config.sampling_freq) & 0xf0) |
                           codec_config.aac_config.channel_count;
      m_configuration[3] = codec_config.aac_config.vbr |
                           ((codec_config.aac_config.bit_rate >> 16) & 0x7f);
      m_configuration[4] = ((codec_config.aac_config.bit_rate >> 8) & 0xff);
      m_configuration[5] = ((codec_config.aac_config.bit_rate) & 0xff);
      ADK_LOG_NOTICE(LOGTAG " %s: [%02x %02x %02x %02x %02x %02x]\n", __func__,
                     m_configuration[0], m_configuration[1], m_configuration[2],
                     m_configuration[3], m_configuration[4],
                     m_configuration[5]);
      break;

    case A2DP_SINK_AUDIO_CODEC_APTX:
      // Append 7 bytes of configuration details
      m_configuration.resize(7);
      m_configuration[0] = (codec_config.aptx_config.vendor_id) & 0xff;
      m_configuration[1] = (codec_config.aptx_config.vendor_id >> 8) & 0xff;
      m_configuration[2] = (codec_config.aptx_config.vendor_id >> 16) & 0xff;
      m_configuration[3] = (codec_config.aptx_config.vendor_id >> 24) & 0xff;
      m_configuration[4] = (codec_config.aptx_config.codec_id) & 0xff;
      m_configuration[5] = (codec_config.aptx_config.codec_id >> 8) & 0xff;
      m_configuration[6] = codec_config.aptx_config.sampling_freq |
                           codec_config.aptx_config.channel_count;
      ADK_LOG_NOTICE(LOGTAG " %s: [%02x %02x %02x %02x %02x %02x %02x]\n",
                     __func__, m_configuration[0], m_configuration[1],
                     m_configuration[2], m_configuration[3], m_configuration[4],
                     m_configuration[5], m_configuration[6]);
      break;

    default:
      ADK_LOG_NOTICE(
          LOGTAG
          " %s: Unsupported codec, dont allow any configuration to be set\n",
          __func__);
      break;
  }
}

bool MediaTransport::mediaTransportInit() {
  ADK_LOG_NOTICE(LOGTAG " -->%s\n", __func__);
  std::string devPath = m_device->getDeviceObjectPath();
  int res;

  m_path = devPath + "/fd" + std::to_string(fdIndex++);

  m_state = State::KIdle;

  // Create socket pair
  if (socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0, m_transportFd) ==
      -1) {
    ADK_LOG_ERROR(LOGTAG " < --%s socket pair creation failed: %d - %s\n",
                  __func__, errno, strerror(errno));
    goto fail;
  }

  m_stopFd = eventfd(0, EFD_NONBLOCK);
  if (m_stopFd == -1) {
    ADK_LOG_ERROR(LOGTAG "m_stopFd creation failed\n", __func__);
    goto fail;
  }

  // Prepare transport buffers and timers to be used 
  if (m_service->m_srvUUID == A2DPSinkService::LOCAL_UUID) {
    m_imtu = A2DP_STREAM_IMTU;
    m_omtu = A2DP_STREAM_OMTU; 
    m_buffer.resize(calculateBufferSize());
    if (m_buffer.size() == 0) {
      goto fail;
    }

    m_timerDuration = DATA_SINK_TIMER_DURATION;
  } else {
    m_timerDuration = DATA_SOURCE_TIMER_DURATION;
  }



  static const sd_bus_vtable sSdTransportVTable[] = {
      SD_BUS_VTABLE_START(0),

      SD_BUS_METHOD("Acquire", nullptr, "hqq", MediaTransport::sd_acquire,
                    SD_BUS_VTABLE_UNPRIVILEGED),
      SD_BUS_METHOD("TryAcquire", nullptr, "hqq",
                    MediaTransport::sd_try_acquire, SD_BUS_VTABLE_UNPRIVILEGED),
      SD_BUS_METHOD("Release", nullptr, nullptr, MediaTransport::sd_release,
                    SD_BUS_VTABLE_UNPRIVILEGED),

      SD_BUS_PROPERTY("Device", "o", MediaTransport::sd_get_device, 0,
                      SD_BUS_VTABLE_PROPERTY_EMITS_CHANGE),
      SD_BUS_PROPERTY("UUID", "s", MediaTransport::sd_get_uuid, 0,
                      SD_BUS_VTABLE_PROPERTY_EMITS_CHANGE),
      SD_BUS_PROPERTY("Codec", "y", MediaTransport::sd_get_codec, 0,
                      SD_BUS_VTABLE_PROPERTY_EMITS_CHANGE),
      SD_BUS_PROPERTY("Configuration", "ay",
                      MediaTransport::sd_get_configuration, 0,
                      SD_BUS_VTABLE_PROPERTY_EMITS_CHANGE),
      SD_BUS_PROPERTY("State", "s", MediaTransport::sd_get_state, 0,
                      SD_BUS_VTABLE_PROPERTY_EMITS_CHANGE),
      SD_BUS_WRITABLE_PROPERTY("Delay", "q", MediaTransport::sd_get_delay,
                               MediaTransport::sd_set_delay, 0,
                               SD_BUS_VTABLE_PROPERTY_EMITS_CHANGE),
      SD_BUS_WRITABLE_PROPERTY("Volume", "q", MediaTransport::sd_get_volume,
                               MediaTransport::sd_set_volume, 0,
                               SD_BUS_VTABLE_PROPERTY_EMITS_CHANGE),

      SD_BUS_VTABLE_END};

  res = sd_bus_add_object_vtable(g_sdbus, &m_sdbusSlot, m_path.c_str(),
                                 MEDIA_TRANSPORT_INTERFACE, sSdTransportVTable,
                                 this);
  if (res < 0) {
    ADK_LOG_NOTICE(LOGTAG "interface init failed on path %s: %d - %s\n",
                   m_path.c_str(), -res, strerror(-res));
    goto fail;
  }

  res = sd_bus_emit_object_added(g_sdbus, m_path.c_str());

  if (res < 0) {
    ADK_LOG_ERROR(LOGTAG
                  "object manager failed to signal new path %s: %d - %s\n",
                  m_path.c_str(), -res, strerror(-res));
    goto fail;
  }
  ADK_LOG_DEBUG(LOGTAG "New transport for codec %d in path %s\n", m_codec,
                m_path.c_str());

  ADK_LOG_NOTICE(LOGTAG " <--%s\n", __func__);
  return true;
fail:
  mediaTransportDeInit();
  return false;
}

bool MediaTransport::mediaTransportInit(
    const btav_codec_config_t &codec_config) {
  if (m_service->m_srvUUID != A2DPSinkService::LOCAL_UUID) {
    ADK_LOG_ERROR(LOGTAG " %s Unsupported service.\n", __func__);
    return false;
  }
  ADK_LOG_NOTICE(
      LOGTAG " %s Codec: %s\n", __func__,
      MediaManager::getCodecInfoString(m_codec, codec_config).c_str());

  updateConfigurationData(codec_config);
  return mediaTransportInit();
}

bool MediaTransport::mediaTransportInit(
    const btav_a2dp_codec_config_t &a2dp_codec_config) {
  if (m_service->m_srvUUID != A2DPSourceService::LOCAL_UUID) {
    ADK_LOG_ERROR(LOGTAG " %s Unsupported service.\n", __func__);
    return false;
  }
  ADK_LOG_NOTICE(LOGTAG " %s %s\n", __func__,
                 a2dp_codec_config.ToString().c_str());

  btav_codec_config_t codec_config;

  switch (a2dp_codec_config.codec_type) {
    case BTAV_A2DP_CODEC_INDEX_SOURCE_SBC:
      m_codec = A2DP_SINK_AUDIO_CODEC_SBC;
      switch (a2dp_codec_config.sample_rate) {
        case BTAV_A2DP_CODEC_SAMPLE_RATE_44100:
          codec_config.sbc_config.samp_freq = SBC_SAMP_FREQ_44;
          break;
        case BTAV_A2DP_CODEC_SAMPLE_RATE_48000:
          codec_config.sbc_config.samp_freq = SBC_SAMP_FREQ_48;
          break;
        case BTAV_A2DP_CODEC_SAMPLE_RATE_16000:
          codec_config.sbc_config.samp_freq = SBC_SAMP_FREQ_16;
          break;
        default:
          codec_config.sbc_config.samp_freq = SBC_SAMP_FREQ_NONE;
          break;
      }
      switch (a2dp_codec_config.channel_mode) {
        case BTAV_A2DP_CODEC_CHANNEL_MODE_MONO:
          codec_config.sbc_config.ch_mode = SBC_CH_MONO;
          break;
        case BTAV_A2DP_CODEC_CHANNEL_MODE_STEREO:
          codec_config.sbc_config.ch_mode = SBC_CH_JOINT;
          break;
        default:
          codec_config.sbc_config.ch_mode = SBC_CH_NONE;
          break;
      }
      codec_config.sbc_config.block_len =
          a2dp_codec_config.codec_specific_1 & 0xff;
      codec_config.sbc_config.num_subbands =
          a2dp_codec_config.codec_specific_2 & 0xff;
      codec_config.sbc_config.alloc_mthd =
          a2dp_codec_config.codec_specific_3 & 0xff;
      codec_config.sbc_config.max_bitpool =
          a2dp_codec_config.codec_specific_4 & 0xff;
      codec_config.sbc_config.min_bitpool =
          a2dp_codec_config.codec_specific_5 & 0xff;
      break;

    case BTAV_A2DP_CODEC_INDEX_SOURCE_APTX:
      m_codec = A2DP_SINK_AUDIO_CODEC_APTX;
      codec_config.aptx_config.vendor_id = 0x0000004f;
      codec_config.aptx_config.codec_id = 0x0001;
      switch (a2dp_codec_config.channel_mode) {
        case BTAV_A2DP_CODEC_CHANNEL_MODE_MONO:
          codec_config.aptx_config.channel_count = APTX_CHANNELS_MONO;
          break;
        case BTAV_A2DP_CODEC_CHANNEL_MODE_STEREO:
          codec_config.aptx_config.channel_count = APTX_CHANNELS_STEREO;
          break;
        default:
          codec_config.aptx_config.channel_count = 0;
          break;
      }
      switch (a2dp_codec_config.sample_rate) {
        case BTAV_A2DP_CODEC_SAMPLE_RATE_44100:
          codec_config.aptx_config.sampling_freq = APTX_SAMPLERATE_44100;
          break;
        case BTAV_A2DP_CODEC_SAMPLE_RATE_48000:
          codec_config.aptx_config.sampling_freq = APTX_SAMPLERATE_48000;
          break;
        default:
          codec_config.aptx_config.sampling_freq = 0;
          break;
      }
      break;

    default:
      ADK_LOG_NOTICE(LOGTAG " %s: Unsupported codec\n", __func__);
      return false;
  }

  updateConfigurationData(codec_config);
  return mediaTransportInit();
}

void MediaTransport::mediaTransportDeInit() {
  ADK_LOG_NOTICE(LOGTAG " --%s\n", __func__);

  sd_bus_emit_object_removed(g_sdbus, m_path.c_str());
  ADK_LOG_DEBUG(LOGTAG "transport object removed");

  sd_bus_slot_unref(m_sdbusSlot);
  m_sdbusSlot = nullptr;

  m_path.clear();

  if (m_transportFd[0] != -1) {
    close(m_transportFd[0]);
    m_transportFd[0] = -1;
  }
  if (m_transportFd[1] != -1) {
    close(m_transportFd[1]);
    m_transportFd[1] = -1;
  }
  if (m_stopFd != -1) {
    close(m_stopFd);
    m_stopFd = -1;
  }
}

void MediaTransport::triggerTransportRelease() {
  bt_bdaddr_t bdAddr = m_device->getDeviceAddr();
  ADK_LOG_NOTICE(
      LOGTAG "%s Endpoint is unregistered, initiate service disconnection\n",
      __func__);
  // Disconnect A2DP as the endpoint is unable to consume
  m_service->disconnect(&bdAddr);
}

std::string MediaTransport::getTransportPath() { return m_path; }

MediaTransport::State MediaTransport::getTransportState() { return m_state; }

std::string MediaTransport::getUUID() const { return m_service->m_srvUUID; }

// Calculates the transaction buffer based on the codec type
// Ref: Bluetooth A2DP Spec Version : 1.0
// Buffer size is calculated as <SINK_DATA_TIMER_DURATION> worth of codec data at
// max bitrate (Stereo, 48KHz, high quality), rounded up

uint32_t MediaTransport::calculateBufferSize() {
  uint32_t bufferSize;
  switch (m_codec) {
    case A2DP_SINK_AUDIO_CODEC_SBC:
      // Max bit rate = 345 kbps @ 48kHz stereo, high quality
      bufferSize = (DATA_SINK_TIMER_DURATION * 345000 + 7999999) / (8 * 1000000);
      break;
    case A2DP_SINK_AUDIO_CODEC_MP3:
      // Max bit rate = 320 kbps stereo
      bufferSize = (DATA_SINK_TIMER_DURATION * 320000 + 7999999) / (8 * 1000000);
      break;
    case A2DP_SINK_AUDIO_CODEC_AAC:
      // TODO: Max bit rate = ??? kbps (assuming 320 as per MP3 for now)
      bufferSize = (DATA_SINK_TIMER_DURATION * 320000 + 7999999) / (8 * 1000000);
      break;
    case A2DP_SINK_AUDIO_CODEC_APTX:
      // Max bit rate = 384 kbps @ 48kHz stereo
      bufferSize = (DATA_SINK_TIMER_DURATION * 384000 + 7999999) / (8 * 1000000);
      break;
    default:
      // TBD: For now other codec types are not supported
      // Hard coded a random buffer size
      bufferSize = 1500;
      break;
  }
  return bufferSize;
}

const char *MediaTransport::to_string(State state) {
  switch (state) {
    case State::KIdle:
      return "idle";
    case State::KPending:
      return "pending";
    case State::KActive:
      return "active";
  }
  return nullptr;
}
