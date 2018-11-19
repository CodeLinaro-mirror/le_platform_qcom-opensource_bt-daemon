/*
Copyright (c) 2016-2018, The Linux Foundation. All rights reserved.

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

#include "A2dpSinkService.hpp"

#include "Adapter.hpp"
#include "Common.hpp"
#include "MediaManager.hpp"

#define LOGTAG "A2DPSinkService "

static btav_sink_callbacks_t sBtA2dpSinkCbs = {
    sizeof(sBtA2dpSinkCbs),
    A2DPSinkService::connectionStateCb,
    A2DPSinkService::audioStateCb,
    A2DPSinkService::audioConfigCb,
};

static btav_sink_vendor_callbacks_t sBtA2dpSinkVendorCbs = {
    sizeof(sBtA2dpSinkVendorCbs), A2DPSinkService::audioFocusRequestVendorCb,
    A2DPSinkService::audioCodecConfigVendorCb,
    A2DPSinkService::audioDataReadVendorCb,
    A2DPSinkService::registrationVendorCb};

A2DPSinkService *A2DPSinkService::gA2dpSinkService = nullptr;

A2DPSinkService::A2DPSinkService(Adapter *pAdapter)
    : A2dpProfileService(pAdapter, LOCAL_UUID, REMOTE_UUID),
      m_btA2dpSinkIF(nullptr),
      m_btA2dpSinkVendorIF(nullptr) {
  gA2dpSinkService = this;
}

A2DPSinkService::~A2DPSinkService() {
  disableService();
  gA2dpSinkService = nullptr;
}

void A2DPSinkService::enableService() {
  ADK_LOG_NOTICE(LOGTAG "enableService\n");
  const bt_interface_t *pBtIf = m_adapter->getBtInterface();
  if (!pBtIf) {
    ADK_LOG_NOTICE(LOGTAG "enableService failed: no Bt interface\n");
    return;
  }

  m_btA2dpSinkIF = (btav_sink_interface_t *)pBtIf->get_profile_interface(
      BT_PROFILE_ADVANCED_AUDIO_SINK_ID);
  m_btA2dpSinkVendorIF =
      (btav_sink_vendor_interface_t *)pBtIf->get_profile_interface(
          BT_PROFILE_ADVANCED_AUDIO_SINK_VENDOR_ID);

  if (!m_btA2dpSinkIF || !m_btA2dpSinkVendorIF) {
    ADK_LOG_NOTICE(LOGTAG "enableService failed: no sink\n");
    return;
  }
  // Init of Vendor Interface takes RTP header as flag
  // parameter"A2DP_SINK_RETREIVE_RTP_HEADER", as of now it is not included
  // during init
  bt_status_t status = m_btA2dpSinkIF->init(&sBtA2dpSinkCbs);
  if (status != BT_STATUS_SUCCESS) {
    ADK_LOG_NOTICE(LOGTAG "failed to init A2DP sink base: %d\n", status);
  }

  uint8_t streamParam =
      A2DP_SINK_RETREIVE_RTP_HEADER | A2DP_SINK_ENABLE_DELAY_REPORTING;
  status = m_btA2dpSinkVendorIF->init_vendor(
      &sBtA2dpSinkVendorCbs, /*max_a2dp_conn*/ 1, 0, streamParam);
  if (status != BT_STATUS_SUCCESS) {
    ADK_LOG_NOTICE(LOGTAG "failed to init A2DP sink vendor: %d\n", status);
  }

  m_state = State::KRunning;
  ADK_LOG_NOTICE(LOGTAG "enableService: running\n");
}

void A2DPSinkService::disableService() {
  ADK_LOG_NOTICE(LOGTAG "disableService\n");
  m_btA2dpSinkVendorIF->audio_focus_state_vendor(0, &m_devAddr);
  // Clear of any object associated with the service like connection and
  // transport if any based on sink connection state
  m_state = State::KStopped;
  m_deviceState = DeviceState::KDisconnected;

  Device *device = gA2dpSinkService->m_adapter->getDevice(m_devAddr);
  if (device) {
    device->devRemoveConnection(gA2dpSinkService->m_srvUUID);
  }

  // Cleanup stack interfaces
  if (m_btA2dpSinkIF) {
    m_btA2dpSinkIF->cleanup();
    m_btA2dpSinkIF = nullptr;
  }
  if (m_btA2dpSinkVendorIF) {
    m_btA2dpSinkVendorIF->cleanup_vendor();
    m_btA2dpSinkVendorIF = nullptr;
  }
}

bool A2DPSinkService::connect(bt_bdaddr_t *devAddr) {
  ADK_LOG_NOTICE(LOGTAG " A2DP Sink connection request\n");
  if (m_deviceState == DeviceState::KConnected ||
      m_deviceState == DeviceState::KPending) {
    ADK_LOG_NOTICE(LOGTAG " A2DP Sink Active connection with %s\n",
                   m_devAddr.ToString().c_str());
    return false;
  }

  // Send the connection request for the device and update the device connection
  // state to pending
  if ((m_btA2dpSinkIF) &&
      (m_btA2dpSinkIF->connect(*devAddr) == BT_STATUS_SUCCESS)) {
    ADK_LOG_NOTICE(LOGTAG
                   " A2DP Sink connection initiated with device with %s\n",
                   devAddr->ToString().c_str());
    m_devAddr = *devAddr;
    m_deviceState = DeviceState::KPending;
    return true;
  }
  return false;
}

bool A2DPSinkService::disconnect(bt_bdaddr_t *devAddr) {
  ADK_LOG_NOTICE(LOGTAG "disconnect\n");
  if (m_deviceState == DeviceState::KDisconnected) {
    ADK_LOG_NOTICE(LOGTAG " No A2DP Sink Active connection available \n");
    return false;
  }
  if (m_devAddr == *devAddr) {
    ADK_LOG_NOTICE(LOGTAG " A2DP Sink DisConnecting from %s\n",
                   m_devAddr.ToString().c_str());
    if (m_btA2dpSinkIF) {
      m_btA2dpSinkIF->disconnect(*devAddr);
      m_deviceState = DeviceState::KPending;
      return true;
    }
  }
  return false;
}

int A2DPSinkService::serviceProcessData(void *data) {
  TransportBuffer *tBuffer = (TransportBuffer *)data;

  if (!tBuffer->buffer) {
    ADK_LOG_NOTICE(LOGTAG
                   " serviceProcessData : Sink Buffer is not allocated\n");
    tBuffer->size = 0;
    return 0;
  }
  if (m_btA2dpSinkVendorIF) {
    tBuffer->size = m_btA2dpSinkVendorIF->get_a2dp_sink_streaming_data_vendor(
        tBuffer->codec, tBuffer->buffer, tBuffer->size);
    return 1;
  }
  ADK_LOG_NOTICE(LOGTAG "serviceProcessData failed\n");
  return -1;
}

void A2DPSinkService::updateDelay(uint16_t delay) {
  m_btA2dpSinkVendorIF->update_qahw_delay_vendor(delay);
}

bool A2DPSinkService::addCodec(const btav_codec_configuration_t &codec) {
  ADK_LOG_DEBUG(LOGTAG "%s: %u (%s)\n", __func__, codec.codec_type,
                MediaManager::getCodecName(codec.codec_type));

  // The A2DP Sink Vendor interface only accepts codec configs with a single
  // sample rate set in the bitfield, so if multiple bits are set, the config
  // must be split into multiple duplicates - one for each sample rate.
  btav_codec_configuration_t split_codec = codec;

  switch (codec.codec_type) {
    case A2DP_SINK_AUDIO_CODEC_PCM:
      // This is likely SBC with the A2DP_SINK_ENABLE_SBC_DECODING flag set in
      // Fluoride to use its own internal decoder (which then outputs PCM)
    case A2DP_SINK_AUDIO_CODEC_SBC: {
      std::vector<uint8_t> rates = {SBC_SAMP_FREQ_48, SBC_SAMP_FREQ_44,
                                    SBC_SAMP_FREQ_32, SBC_SAMP_FREQ_16};
      for (auto &rate : rates) {
        if (codec.codec_config.sbc_config.samp_freq & rate) {
          split_codec.codec_config.sbc_config.samp_freq = rate;
          m_codecList.push_back(split_codec);
        }
      }
    } break;

    case A2DP_SINK_AUDIO_CODEC_MP3: {
      std::vector<uint8_t> layers = {MP3_LAYER_1, MP3_LAYER_2, MP3_LAYER_3};
      std::vector<uint8_t> rates = {MP3_SAMP_FREQ_48000, MP3_SAMP_FREQ_44100,
                                    MP3_SAMP_FREQ_32000, MP3_SAMP_FREQ_24000,
                                    MP3_SAMP_FREQ_22050, MP3_SAMP_FREQ_16000};
      for (auto &layer : layers) {
        for (auto &rate : rates) {
          if (codec.codec_config.mp3_config.layer & layer) {
            if (codec.codec_config.mp3_config.sampling_freq & rate) {
              split_codec.codec_config.mp3_config.layer = layer;
              split_codec.codec_config.mp3_config.sampling_freq = rate;
              m_codecList.push_back(split_codec);
            }
          }
        }
      }
    } break;

    case A2DP_SINK_AUDIO_CODEC_AAC: {
      std::vector<uint8_t> obj_types = {
          AAC_OBJ_TYPE_MPEG_2_AAC_LC, AAC_OBJ_TYPE_MPEG_4_AAC_LC,
          AAC_OBJ_TYPE_MPEG_4_AAC_LTP, AAC_OBJ_TYPE_MPEG_4_AAC_SCA};
      std::vector<uint16_t> rates = {
          AAC_SAMP_FREQ_96000, AAC_SAMP_FREQ_88200, AAC_SAMP_FREQ_64000,
          AAC_SAMP_FREQ_48000, AAC_SAMP_FREQ_44100, AAC_SAMP_FREQ_32000,
          AAC_SAMP_FREQ_24000, AAC_SAMP_FREQ_22050, AAC_SAMP_FREQ_16000,
          AAC_SAMP_FREQ_12000, AAC_SAMP_FREQ_11025, AAC_SAMP_FREQ_8000};
      for (auto &type : obj_types) {
        for (auto &rate : rates) {
          if (codec.codec_config.aac_config.obj_type & type) {
            if (codec.codec_config.aac_config.sampling_freq & rate) {
              split_codec.codec_config.aac_config.obj_type = type;
              split_codec.codec_config.aac_config.sampling_freq = rate;
              m_codecList.push_back(split_codec);
            }
          }
        }
      }
    } break;

    case A2DP_SINK_AUDIO_CODEC_APTX: {
      std::vector<uint8_t> rates = {APTX_SAMPLERATE_48000,
                                    APTX_SAMPLERATE_44100};
      for (auto &rate : rates) {
        if (codec.codec_config.aptx_config.sampling_freq & rate) {
          split_codec.codec_config.aptx_config.sampling_freq = rate;
          m_codecList.push_back(split_codec);
        }
      }
    } break;

    default:
      ADK_LOG_ERROR(LOGTAG "%s: Codec type not supported\n", __func__);
      return false;
  }

  return true;
}

void A2DPSinkService::updateSupportedCodecs() {
  if (!m_btA2dpSinkVendorIF) {
    ADK_LOG_INFO(LOGTAG "%s: no service (yet)", __func__);
    return;
  }

  bt_status_t status =
      m_btA2dpSinkVendorIF->update_supported_codecs_param_vendor(
          const_cast<btav_codec_configuration_t *>(m_codecList.data()),
          m_codecList.size());
  if (status != BT_STATUS_SUCCESS) {
    ADK_LOG_ERROR(LOGTAG "%s: failed, status = %d", __func__, status);
    return;
  }
  ADK_LOG_NOTICE(LOGTAG "%s: codecs updated", __func__);
}

void A2DPSinkService::connectionStateCb(const RawAddress &bd_addr,
                                        btav_connection_state_t state) {
  ADK_LOG_NOTICE(LOGTAG "%s: state %d", __func__, state);
  struct CallbackData {
    btav_connection_state_t state;
    bt_bdaddr_t bd_addr;
  };
  std::shared_ptr<CallbackData> data =
      std::make_shared<CallbackData>(CallbackData{state, bd_addr});
  queueBtCallback([data](void) -> void {
    Device *device = gA2dpSinkService->m_adapter->getDevice(data->bd_addr);
    if (!device) {
      return;
    }

    switch (data->state) {
      case BTAV_CONNECTION_STATE_DISCONNECTED: {
        gA2dpSinkService->m_deviceState = DeviceState::KDisconnected;
        gA2dpSinkService->m_devAddr = {};
        // Clear configuration (clears end point configuration and corresponding
        // transport)
        std::shared_ptr<MediaTransport> transport = device->getTransport();
        if (transport) {
          if (!gA2dpSinkService->m_adapter->m_mediaManager
                   ->findAndClearConfiguration(transport->getCodec(),
                                               LOCAL_UUID)) {
            ADK_LOG_ERROR(
                LOGTAG
                " Device::devClearConfiguration setConfiguration failed\n");
          }
          device->setTransport({});
        }

        // Need to Call the device associated with disconnection to free any
        // resource associated with the connection
        device->devRemoveConnection(gA2dpSinkService->m_srvUUID);
        // Update vendor interface state in Fluoride
        gA2dpSinkService->m_btA2dpSinkVendorIF->audio_focus_state_vendor(
            0, &data->bd_addr);
      } break;
      case BTAV_CONNECTION_STATE_CONNECTING:
        gA2dpSinkService->m_deviceState = DeviceState::KPending;
        gA2dpSinkService->m_devAddr = data->bd_addr;
        // Can notify the agent waiting for connection state after connection
        // request as the connection is in progress
        break;
      case BTAV_CONNECTION_STATE_CONNECTED:
        gA2dpSinkService->m_deviceState = DeviceState::KConnected;
        gA2dpSinkService->m_devAddr = data->bd_addr;
        // Should notify the state change to all registered callers
        device->devAddConnection(gA2dpSinkService->m_srvUUID);
        break;
      case BTAV_CONNECTION_STATE_DISCONNECTING:
        gA2dpSinkService->m_deviceState = DeviceState::KPending;
        gA2dpSinkService->m_devAddr = data->bd_addr;
        break;
    }
  });
}

void A2DPSinkService::audioStateCb(const RawAddress &bd_addr,
                                   btav_audio_state_t state) {
  ADK_LOG_NOTICE(LOGTAG "%s: state %d", __func__, state);
  struct CallbackData {
    btav_audio_state_t state;
    bt_bdaddr_t bd_addr;
  };
  std::shared_ptr<CallbackData> data =
      std::make_shared<CallbackData>(CallbackData{state, bd_addr});
  queueBtCallback([data](void) -> void {
    Device *device = gA2dpSinkService->m_adapter->getDevice(data->bd_addr);
    if (!device) {
      return;
    }
    std::shared_ptr<MediaTransport> transport = device->getTransport();
    if (!transport) {
      return;
    }

    switch (data->state) {
      case BTAV_AUDIO_STATE_STARTED:
        if ((transport->getTransportState() == MediaTransport::State::KIdle) &&
            gA2dpSinkService->m_btA2dpSinkVendorIF) {
          // Update vendor interface state in Fluoride
          gA2dpSinkService->m_btA2dpSinkVendorIF
              ->update_streaming_device_vendor(&data->bd_addr);
          gA2dpSinkService->m_btA2dpSinkVendorIF->audio_focus_state_vendor(
              3, &data->bd_addr);

          // Signal transport, start timer to fetch and feed data
          transport->startMediaTransport();
          ADK_LOG_NOTICE(LOGTAG " Audio Started:%d\n", data->state);
        }
        break;
      case BTAV_AUDIO_STATE_REMOTE_SUSPEND:
        ADK_LOG_NOTICE(LOGTAG " Audio Suspended\n");
        // Fall through
      case BTAV_AUDIO_STATE_STOPPED:
        // Signal transport to stop, cancel data timer
        if ((transport->getTransportState() != MediaTransport::State::KIdle) &&
            gA2dpSinkService->m_btA2dpSinkVendorIF) {
          transport->stopMediaTransport();
          gA2dpSinkService->m_btA2dpSinkVendorIF->audio_focus_state_vendor(
              0, &data->bd_addr);
          ADK_LOG_NOTICE(LOGTAG " Audio Stopped:%d\n", data->state);
        }
        break;
      default:
        break;
    }
  });
}

void A2DPSinkService::audioConfigCb(const RawAddress &bd_addr,
                                    uint32_t sample_rate,
                                    uint8_t channel_count) {
  ADK_LOG_NOTICE(LOGTAG "%s", __func__);
}

void A2DPSinkService::audioFocusRequestVendorCb(bt_bdaddr_t *bd_addr) {
  ADK_LOG_NOTICE(LOGTAG "%s", __func__);
}

void A2DPSinkService::audioCodecConfigVendorCb(
    bt_bdaddr_t *bd_addr, uint16_t codec_type,
    btav_codec_config_t codec_config) {
  ADK_LOG_NOTICE(LOGTAG "%s: type %d", __func__, codec_type);
  struct CallbackData {
    bt_bdaddr_t bd_addr;
    uint16_t codec_type;
    btav_codec_config_t codec_config;
  };
  std::shared_ptr<CallbackData> data = std::make_shared<CallbackData>(
      CallbackData{*bd_addr, codec_type, codec_config});
  queueBtCallback([data](void) -> void {

    // create media transport interface and send set config to the end point
    Device *device = gA2dpSinkService->m_adapter->getDevice(data->bd_addr);
    if (!device) {
      return;
    }

    // Create the transport
    std::shared_ptr<MediaTransport> transport =
        std::make_shared<MediaTransport>(device, gA2dpSinkService,
                                         data->codec_type);
    device->setTransport(transport);

    // Initialize the media transport with the codec parameters
    if (!transport->mediaTransportInit(data->codec_config)) {
      ADK_LOG_ERROR(LOGTAG
                    "Device::devSetConfiguration mediaTransportInit failed \n");
      // TODO Have to initiate disconnection of the profile as there isn't any
      // media endpoint available  for the connected codec configuration from
      // app.
    }

    // Update the details to the end point
    if (!gA2dpSinkService->m_adapter->m_mediaManager->setConfiguration(
            transport)) {
      ADK_LOG_ERROR(LOGTAG "setConfiguration failed\n");
      // TO-FIX:
      // Temporary hack -  don't disconnect the BT ACL link until
      // the MediaTransport interface is ready
      // transport->triggerTransportRelease();
    }
  });
}

void A2DPSinkService::audioDataReadVendorCb(bt_bdaddr_t *bd_addr) {
  ADK_LOG_NOTICE(LOGTAG "%s", __func__);
}

void A2DPSinkService::registrationVendorCb(bool state) {
  ADK_LOG_NOTICE(LOGTAG "%s", __func__);
}
