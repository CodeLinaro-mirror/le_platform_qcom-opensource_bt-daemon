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

#include "A2dpSourceService.hpp"

#include "Adapter.hpp"
#include "Common.hpp"
#include "MediaManager.hpp"

#define LOGTAG "A2DPSourceService "

static btav_source_callbacks_t sBtA2dpSourceCbs = {
    sizeof(sBtA2dpSourceCbs), A2DPSourceService::connectionStateCb,
    A2DPSourceService::audioStateCb, A2DPSourceService::audioConfigCb};

static btav_vendor_callbacks_t sBtA2dpSourceVendorCbs = {
    sizeof(sBtA2dpSourceVendorCbs),
    A2DPSourceService::connectionPriorityVendorCb,  // TODO: probably not needed
                                                    // (no longer in btapp)
    nullptr, nullptr, nullptr, nullptr, nullptr,
    A2DPSourceService::mtuPacketTypeVendorCb,
    A2DPSourceService::registrationVendorCb};

A2DPSourceService *A2DPSourceService::gA2dpSourceService = nullptr;

A2DPSourceService::A2DPSourceService(Adapter *pAdapter)
    : A2dpProfileService(pAdapter, LOCAL_UUID, REMOTE_UUID),
      m_btA2dpSourceIF(nullptr),
      m_btA2dpSourceVendorIF(nullptr) {
  ADK_LOG_NOTICE(LOGTAG "%s\n", __func__);
  gA2dpSourceService = this;
}

A2DPSourceService::~A2DPSourceService() {
  ADK_LOG_NOTICE(LOGTAG "%s\n", __func__);
  disableService();
  gA2dpSourceService = nullptr;
}

void A2DPSourceService::enableService() {
  ADK_LOG_NOTICE(LOGTAG "%s\n", __func__);
  // A2dpSrc service is enabled when the Adapter is powered up

  const bt_interface_t *pBtIf = m_adapter->getBtInterface();
  if (!pBtIf) {
    // Leaves state of this service as STOPPED to signal it is not ready ???
    ADK_LOG_ERROR(LOGTAG "enableService failed: no Bt interface\n");
    return;
  }

  // Get the Fluoride interfaces for a2dpSrc profile and vendor extensions
  m_btA2dpSourceIF = (btav_source_interface_t *)pBtIf->get_profile_interface(
      BT_PROFILE_ADVANCED_AUDIO_ID);
  m_btA2dpSourceVendorIF =
      (btav_vendor_interface_t *)pBtIf->get_profile_interface(
          BT_PROFILE_ADVANCED_AUDIO_VENDOR_ID);

  if (!m_btA2dpSourceIF || !m_btA2dpSourceVendorIF) {
    // Leaves state of this service as STOPPED to signal it is not ready ???
    ADK_LOG_ERROR(LOGTAG
                  "enableService failed: no bt a2dpsrc profile interface\n");
    return;
  }

  bt_status_t status =
      m_btA2dpSourceIF->init(&sBtA2dpSourceCbs, 1, m_codecList);
  if (status != BT_STATUS_SUCCESS) {
    // Leaves state of this service as STOPPED to signal it is not ready ???
    ADK_LOG_ERROR(LOGTAG "failed to init a2dpsrc profile: %d\n", status);
    return;
  }

  // Set A2DP_SRC_PUMP_ENCODED_DATA while testing.
  uint8_t streamParam =
      A2DP_SRC_ENABLE_DELAY_REPORTING | A2DP_SRC_PUMP_ENCODED_DATA;
  status = m_btA2dpSourceVendorIF->init_vendor(
      &sBtA2dpSourceVendorCbs, /*max_a2dp_conn*/ 1, /*a2dp_multicast_state*/ 0,
      streamParam);

  if (status != BT_STATUS_SUCCESS) {
    ADK_LOG_ERROR(LOGTAG "failed to init A2DP source vendor: %d\n", status);
    // Leaves state of this service as STOPPED to signal it is not ready ???
    return;
  }

  m_state = State::KRunning;
  ADK_LOG_NOTICE(LOGTAG "enableService: running\n");
}

void A2DPSourceService::disableService() {
  ADK_LOG_NOTICE(LOGTAG "%s\n", __func__);
  // A2dpSrc service will be disabled both on destruction
  // or when the Adapter is powered off

  m_state = State::KStopped;
  m_deviceState = DeviceState::KDisconnected;

  // Free any resource associated with this connection
  Device *device = gA2dpSourceService->m_adapter->getDevice(m_devAddr);
  if (device) {
    device->devRemoveConnection(gA2dpSourceService->m_srvUUID);
  }

  // Cleanup stack interfaces
  if (m_btA2dpSourceIF) {
    m_btA2dpSourceIF->cleanup();
    m_btA2dpSourceIF = nullptr;
  }
  if (m_btA2dpSourceVendorIF) {
    m_btA2dpSourceVendorIF->cleanup_vendor();
    m_btA2dpSourceVendorIF = nullptr;
  }
}

bool A2DPSourceService::connect(bt_bdaddr_t *devAddr) {
  ADK_LOG_NOTICE(LOGTAG "%s - A2DP Source connection request", __func__);
  if (m_deviceState == DeviceState::KConnected ||
      m_deviceState == DeviceState::KPending) {
    ADK_LOG_NOTICE(LOGTAG " A2DP Source Active connection with %s\n",
                   m_devAddr.ToString().c_str());
    // Do not send a new connection request, profile is already connected
    // or a connected request is already in progress.
    return false;
  }

  // Send the connection request for the device and
  // update the device connection state to pending
  if ((m_btA2dpSourceIF) &&
      (m_btA2dpSourceIF->connect(*devAddr) == BT_STATUS_SUCCESS)) {
    ADK_LOG_NOTICE(LOGTAG
                   " A2DP Source connection initiated with device with %s\n",
                   devAddr->ToString().c_str());
    m_devAddr = *devAddr;
    // Change the state to reflect request in progress.
    m_deviceState = DeviceState::KPending;
    return true;
  }
  return false;
}

bool A2DPSourceService::disconnect(bt_bdaddr_t *devAddr) {
  ADK_LOG_NOTICE(LOGTAG "disconnect\n");
  if (m_deviceState == DeviceState::KDisconnected) {
    ADK_LOG_NOTICE(LOGTAG " No A2DP Source Active connection available \n");
    // Do not send a new disconnection request,
    // profile is already disconnected.
    return false;
  }

  // Send the connection request for the device and
  // update the device connection state to pending
  if ((m_devAddr == *devAddr) && (m_btA2dpSourceIF)) {
    ADK_LOG_NOTICE(LOGTAG " A2DP Source DisConnecting from %s\n",
                   m_devAddr.ToString().c_str());
    m_btA2dpSourceIF->disconnect(*devAddr);

    // Change the state to reflect request in progress.
    m_deviceState = DeviceState::KPending;
    return true;
  }
}

int A2DPSourceService::serviceProcessData(void *data) {
  // ADK_LOG_NOTICE(LOGTAG "%s", __func__);

  TransportBuffer *tBuffer = (TransportBuffer *)data;

  if (!tBuffer->buffer) {
    ADK_LOG_NOTICE(LOGTAG
                   " serviceProcessData : Source Buffer is not allocated\n");
    tBuffer->size = 0;
    return 0;
  }
  if (m_btA2dpSourceVendorIF) {
    return (m_btA2dpSourceVendorIF->btav_send_encoded_data_vendor(
        &m_devAddr, tBuffer->buffer, tBuffer->size, tBuffer->codec));
  }

  ADK_LOG_NOTICE(LOGTAG "serviceProcessData failed\n");
  return -1;
}

static btav_a2dp_codec_index_t getA2dpCodecIndex(uint8_t a2dp_codec) {
  switch (a2dp_codec) {
    case A2DP_SINK_AUDIO_CODEC_SBC:
      return BTAV_A2DP_CODEC_INDEX_SOURCE_SBC;
    case A2DP_SINK_AUDIO_CODEC_AAC:
      return BTAV_A2DP_CODEC_INDEX_SOURCE_AAC;
    case A2DP_SINK_AUDIO_CODEC_APTX:
      return BTAV_A2DP_CODEC_INDEX_SOURCE_APTX;
    default:
      ADK_LOG_WARNING(LOGTAG "%s: Unsupported A2DP codec (%d)", __func__,
                      a2dp_codec);
      return BTAV_A2DP_CODEC_INDEX_MAX;
  }
}

static btav_a2dp_codec_sample_rate_t getA2dpCodecSampleRate(
    btav_sbc_codec_config_t sbc_config) {
  btav_a2dp_codec_sample_rate_t rate = BTAV_A2DP_CODEC_SAMPLE_RATE_NONE;
  if (sbc_config.samp_freq & SBC_SAMP_FREQ_16) {
    rate = static_cast<btav_a2dp_codec_sample_rate_t>(
        rate | BTAV_A2DP_CODEC_SAMPLE_RATE_16000);
  }
  if (sbc_config.samp_freq & SBC_SAMP_FREQ_44) {
    rate = static_cast<btav_a2dp_codec_sample_rate_t>(
        rate | BTAV_A2DP_CODEC_SAMPLE_RATE_44100);
  }
  if (sbc_config.samp_freq & SBC_SAMP_FREQ_48) {
    rate = static_cast<btav_a2dp_codec_sample_rate_t>(
        rate | BTAV_A2DP_CODEC_SAMPLE_RATE_48000);
  }
  if (rate == BTAV_A2DP_CODEC_SAMPLE_RATE_NONE) {
    ADK_LOG_WARNING(LOGTAG "%s: Unsupported SBC sample rate 0x%02x", __func__,
                    sbc_config.samp_freq);
  }
  return rate;
}

static btav_a2dp_codec_sample_rate_t getA2dpCodecSampleRate(
    btav_aac_codec_config_t aac_config) {
  btav_a2dp_codec_sample_rate_t rate = BTAV_A2DP_CODEC_SAMPLE_RATE_NONE;
  if (aac_config.sampling_freq & AAC_SAMP_FREQ_16000) {
    rate = static_cast<btav_a2dp_codec_sample_rate_t>(
        rate | BTAV_A2DP_CODEC_SAMPLE_RATE_16000);
  }
  if (aac_config.sampling_freq & AAC_SAMP_FREQ_24000) {
    rate = static_cast<btav_a2dp_codec_sample_rate_t>(
        rate | BTAV_A2DP_CODEC_SAMPLE_RATE_24000);
  }
  if (aac_config.sampling_freq & AAC_SAMP_FREQ_44100) {
    rate = static_cast<btav_a2dp_codec_sample_rate_t>(
        rate | BTAV_A2DP_CODEC_SAMPLE_RATE_44100);
  }
  if (aac_config.sampling_freq & AAC_SAMP_FREQ_48000) {
    rate = static_cast<btav_a2dp_codec_sample_rate_t>(
        rate | BTAV_A2DP_CODEC_SAMPLE_RATE_48000);
  }
  if (aac_config.sampling_freq & AAC_SAMP_FREQ_88200) {
    rate = static_cast<btav_a2dp_codec_sample_rate_t>(
        rate | BTAV_A2DP_CODEC_SAMPLE_RATE_88200);
  }
  if (aac_config.sampling_freq & AAC_SAMP_FREQ_96000) {
    rate = static_cast<btav_a2dp_codec_sample_rate_t>(
        rate | BTAV_A2DP_CODEC_SAMPLE_RATE_96000);
  }
  if (rate == BTAV_A2DP_CODEC_SAMPLE_RATE_NONE) {
    ADK_LOG_WARNING(LOGTAG "%s: Unsupported AAC sample rate 0x%04x", __func__,
                    aac_config.sampling_freq);
  }
  return rate;
}

static btav_a2dp_codec_sample_rate_t getA2dpCodecSampleRate(
    btav_aptx_codec_config_t aptx_config) {
  btav_a2dp_codec_sample_rate_t rate = BTAV_A2DP_CODEC_SAMPLE_RATE_NONE;
  if (aptx_config.sampling_freq & APTX_SAMPLERATE_44100) {
    rate = static_cast<btav_a2dp_codec_sample_rate_t>(
        rate | BTAV_A2DP_CODEC_SAMPLE_RATE_44100);
  }
  if (aptx_config.sampling_freq & APTX_SAMPLERATE_48000) {
    rate = static_cast<btav_a2dp_codec_sample_rate_t>(
        rate | BTAV_A2DP_CODEC_SAMPLE_RATE_48000);
  }
  if (rate == BTAV_A2DP_CODEC_SAMPLE_RATE_NONE) {
    ADK_LOG_WARNING(LOGTAG "%s: Unsupported APTX sample rate 0x%02x", __func__,
                    aptx_config.sampling_freq);
  }
  return rate;
}

static btav_a2dp_codec_channel_mode_t getA2dpCodecChannelMode(
    btav_sbc_codec_config_t sbc_config) {
  btav_a2dp_codec_channel_mode_t mode = BTAV_A2DP_CODEC_CHANNEL_MODE_NONE;
  if (sbc_config.ch_mode & SBC_CH_MONO) {
    mode = static_cast<btav_a2dp_codec_channel_mode_t>(
        mode | BTAV_A2DP_CODEC_CHANNEL_MODE_MONO);
  }
  if (sbc_config.ch_mode & SBC_CH_DUAL || sbc_config.ch_mode & SBC_CH_STEREO ||
      sbc_config.ch_mode & SBC_CH_JOINT) {
    mode = static_cast<btav_a2dp_codec_channel_mode_t>(
        mode | BTAV_A2DP_CODEC_CHANNEL_MODE_STEREO);
  }
  if (mode == BTAV_A2DP_CODEC_CHANNEL_MODE_NONE) {
    ADK_LOG_WARNING(LOGTAG "%s: Unsupported SBC channel mode 0x%02x", __func__,
                    sbc_config.ch_mode);
  }
  return mode;
}

static btav_a2dp_codec_channel_mode_t getA2dpCodecChannelMode(
    btav_aac_codec_config_t aac_config) {
  btav_a2dp_codec_channel_mode_t mode = BTAV_A2DP_CODEC_CHANNEL_MODE_NONE;
  if (aac_config.channel_count & AAC_CHANNELS_1) {
    mode = static_cast<btav_a2dp_codec_channel_mode_t>(
        mode | BTAV_A2DP_CODEC_CHANNEL_MODE_MONO);
  }
  if (aac_config.channel_count & AAC_CHANNELS_2) {
    mode = static_cast<btav_a2dp_codec_channel_mode_t>(
        mode | BTAV_A2DP_CODEC_CHANNEL_MODE_STEREO);
  }
  if (mode == BTAV_A2DP_CODEC_CHANNEL_MODE_NONE) {
    ADK_LOG_WARNING(LOGTAG "%s: Unsupported AAC channel count 0x%02x", __func__,
                    aac_config.channel_count);
  }
  return mode;
}

static btav_a2dp_codec_channel_mode_t getA2dpCodecChannelMode(
    btav_aptx_codec_config_t aptx_config) {
  btav_a2dp_codec_channel_mode_t mode = BTAV_A2DP_CODEC_CHANNEL_MODE_NONE;
  if (aptx_config.channel_count & APTX_CHANNELS_MONO) {
    mode = static_cast<btav_a2dp_codec_channel_mode_t>(
        mode | BTAV_A2DP_CODEC_CHANNEL_MODE_MONO);
  }
  if (aptx_config.channel_count & APTX_CHANNELS_STEREO) {
    mode = static_cast<btav_a2dp_codec_channel_mode_t>(
        mode | BTAV_A2DP_CODEC_CHANNEL_MODE_STEREO);
  }
  if (mode == BTAV_A2DP_CODEC_CHANNEL_MODE_NONE) {
    ADK_LOG_WARNING(LOGTAG "%s: Unsupported APTX channel count 0x%02x",
                    __func__, aptx_config.channel_count);
  }
  return mode;
}

static bool getA2dpCodecConfig(const btav_codec_configuration_t &codec,
                               btav_a2dp_codec_config_t &a2dp_codec_config) {
  switch (codec.codec_type) {
    case A2DP_SINK_AUDIO_CODEC_SBC:
      a2dp_codec_config.codec_type = BTAV_A2DP_CODEC_INDEX_SOURCE_SBC;
      a2dp_codec_config.sample_rate =
          getA2dpCodecSampleRate(codec.codec_config.sbc_config);
      a2dp_codec_config.channel_mode =
          getA2dpCodecChannelMode(codec.codec_config.sbc_config);
      a2dp_codec_config.codec_specific_1 =
          codec.codec_config.sbc_config.block_len;
      a2dp_codec_config.codec_specific_2 =
          codec.codec_config.sbc_config.num_subbands;
      a2dp_codec_config.codec_specific_3 =
          codec.codec_config.sbc_config.alloc_mthd;
      a2dp_codec_config.codec_specific_4 =
          codec.codec_config.sbc_config.max_bitpool;
      a2dp_codec_config.codec_specific_5 =
          codec.codec_config.sbc_config.min_bitpool;
      break;

    case A2DP_SINK_AUDIO_CODEC_AAC:
      a2dp_codec_config.codec_type = BTAV_A2DP_CODEC_INDEX_SOURCE_AAC;
      a2dp_codec_config.sample_rate =
          getA2dpCodecSampleRate(codec.codec_config.aac_config);
      a2dp_codec_config.channel_mode =
          getA2dpCodecChannelMode(codec.codec_config.aac_config);
      break;

    case A2DP_SINK_AUDIO_CODEC_APTX:
      a2dp_codec_config.codec_type = BTAV_A2DP_CODEC_INDEX_SOURCE_APTX;
      a2dp_codec_config.sample_rate =
          getA2dpCodecSampleRate(codec.codec_config.aptx_config);
      a2dp_codec_config.channel_mode =
          getA2dpCodecChannelMode(codec.codec_config.aptx_config);
      break;

    default:
      ADK_LOG_ERROR(LOGTAG "%s: Unsupported codec (%d)", __func__,
                    codec.codec_type);
      return false;
  }

  if (a2dp_codec_config.sample_rate == BTAV_A2DP_CODEC_SAMPLE_RATE_NONE ||
      a2dp_codec_config.channel_mode == BTAV_A2DP_CODEC_CHANNEL_MODE_NONE) {
    return false;
  }

  return true;
}

bool A2DPSourceService::addCodec(const btav_codec_configuration_t &codec) {
  ADK_LOG_DEBUG(LOGTAG "%s: %u  (%s)\n", __func__, codec.codec_type,
                MediaManager::getCodecName(codec.codec_type));

  btav_a2dp_codec_config_t a2dp_codec_config;

  if (!getA2dpCodecConfig(codec, a2dp_codec_config)) {
    ADK_LOG_ERROR(LOGTAG "%s: Could not convert codec config to new format\n",
                  __func__);
    return false;
  }

  a2dp_codec_config.codec_priority = BTAV_A2DP_CODEC_PRIORITY_DEFAULT;
  a2dp_codec_config.bits_per_sample = BTAV_A2DP_CODEC_BITS_PER_SAMPLE_16;

  m_codecList.push_back(a2dp_codec_config);
  return true;
}

void A2DPSourceService::updateSupportedCodecs() {
  ADK_LOG_NOTICE(LOGTAG "%s", __func__);

  if (!m_btA2dpSourceIF) {
    ADK_LOG_INFO(LOGTAG "%s: no bt service (adapter is not enabled yet)",
                 __func__);
    return;
  }

  bt_status_t status = m_btA2dpSourceIF->config_codec(m_devAddr, m_codecList);

  if (status != BT_STATUS_SUCCESS) {
    ADK_LOG_ERROR(LOGTAG "%s: failed, status = %d", __func__, status);
    return;
  }

  ADK_LOG_NOTICE(LOGTAG "%s: codecs updated", __func__);
}

void A2DPSourceService::connectionStateCb(const RawAddress &bd_addr,
                                          btav_connection_state_t state) {
  ADK_LOG_NOTICE(LOGTAG "%s: state %d", __func__, state);
  struct CallbackData {
    btav_connection_state_t state;
    bt_bdaddr_t bd_addr;
  };
  std::shared_ptr<CallbackData> data =
      std::make_shared<CallbackData>(CallbackData{state, bd_addr});
  queueBtCallback([data](void) -> void {
    Device *device = gA2dpSourceService->m_adapter->getDevice(data->bd_addr);
    if (!device) {
      return;
    }

    switch (data->state) {
      case BTAV_CONNECTION_STATE_DISCONNECTED: {
        gA2dpSourceService->m_deviceState = DeviceState::KDisconnected;
        gA2dpSourceService->m_devAddr = {};
        // Clear configuration (clears end point configuration and
        // corresponding transport)
        std::shared_ptr<MediaTransport> transport = device->getTransport();
        if (transport) {
          if (!gA2dpSourceService->m_adapter->m_mediaManager
                   ->findAndClearConfiguration(transport->getCodec(),
                                               LOCAL_UUID)) {
            ADK_LOG_ERROR(
                LOGTAG
                " Device::devClearConfiguration setConfiguration failed\n");
          }
          device->setTransport({});
        }
        // Free any resource associated with this connection
        device->devRemoveConnection(gA2dpSourceService->m_srvUUID);
      } break;
      case BTAV_CONNECTION_STATE_CONNECTING:
        gA2dpSourceService->m_deviceState = DeviceState::KPending;
        gA2dpSourceService->m_devAddr = data->bd_addr;
        // Can notify the agent waiting for connection state after connection
        // request as the connection is in progress
        break;
      case BTAV_CONNECTION_STATE_CONNECTED: {
        gA2dpSourceService->m_deviceState = DeviceState::KConnected;
        gA2dpSourceService->m_devAddr = data->bd_addr;
        // Should notify the state change to all registered callers
        device->devAddConnection(gA2dpSourceService->m_srvUUID);

        // TODO: would this be better done on avrcptg connectCb? or somewhere
        // else?
        int ret = gA2dpSourceService->m_btA2dpSourceVendorIF->start_stream(
            &data->bd_addr);
        ADK_LOG_NOTICE(
            LOGTAG " -BTAV_CONNECTION_STATE_CONNECTED start_stream %d\n", ret);
      } break;
      case BTAV_CONNECTION_STATE_DISCONNECTING:
        gA2dpSourceService->m_deviceState = DeviceState::KPending;
        gA2dpSourceService->m_devAddr = data->bd_addr;
        break;
    }
  });
}

void A2DPSourceService::audioStateCb(const RawAddress &bd_addr,
                                     btav_audio_state_t state) {
  ADK_LOG_NOTICE(LOGTAG "%s: state %d", __func__, state);
  struct CallbackData {
    btav_audio_state_t state;
    bt_bdaddr_t bd_addr;
  };
  std::shared_ptr<CallbackData> data =
      std::make_shared<CallbackData>(CallbackData{state, bd_addr});
  queueBtCallback([data](void) -> void {
    Device *device = gA2dpSourceService->m_adapter->getDevice(data->bd_addr);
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
            gA2dpSourceService->m_btA2dpSourceVendorIF) {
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
            gA2dpSourceService->m_btA2dpSourceVendorIF) {
          transport->stopMediaTransport();
          ADK_LOG_NOTICE(LOGTAG " Audio Stopped:%d\n", data->state);
        }
        break;
      default:
        break;
    }
  });
}

void A2DPSourceService::connectionPriorityVendorCb(bt_bdaddr_t *bd_addr) {
  ADK_LOG_NOTICE(LOGTAG "%s", __func__);
  struct CallbackData {
    bt_bdaddr_t bd_addr;
  };
  std::shared_ptr<CallbackData> data =
      std::make_shared<CallbackData>(CallbackData{*bd_addr});
  queueBtCallback([data](void) -> void {
    gA2dpSourceService->m_btA2dpSourceVendorIF->allow_connection_vendor(
        1, &data->bd_addr);
    return;
  });
}

void A2DPSourceService::audioConfigCb(
    const RawAddress &bd_addr, btav_a2dp_codec_config_t codec_config,
    std::vector<btav_a2dp_codec_config_t> codecs_local_capabilities) {
  ADK_LOG_NOTICE(LOGTAG "%s: type %s", __func__,
                 codec_config.ToString().c_str());
  struct CallbackData {
    bt_bdaddr_t bd_addr;
    btav_a2dp_codec_config_t codec_config;
    std::vector<btav_a2dp_codec_config_t> codecs_local_capabilities;
  };
  std::shared_ptr<CallbackData> data = std::make_shared<CallbackData>(
      CallbackData{bd_addr, codec_config, codecs_local_capabilities});
  queueBtCallback([data](void) -> void {

    // create media transport interface and send set config to the end point
    Device *device = gA2dpSourceService->m_adapter->getDevice(data->bd_addr);
    if (!device) {
      return;
    }

    // Create the transport
    std::shared_ptr<MediaTransport> transport =
        std::make_shared<MediaTransport>(device, gA2dpSourceService,
                                         data->codec_config.codec_type);
    device->setTransport(transport);

    // Initialize the media transport with the codec parameters
    if (!transport->mediaTransportInit(data->codec_config)) {
      ADK_LOG_ERROR(LOGTAG
                    "Device::devSetConfiguration mediaTransportInit failed \n");
      // TODO
    }

    // Update the details to the end point
    if (!gA2dpSourceService->m_adapter->m_mediaManager->setConfiguration(
            transport)) {
      ADK_LOG_ERROR(LOGTAG "setConfiguration failed\n");
      transport->triggerTransportRelease();
    }
  });
}

void A2DPSourceService::mtuPacketTypeVendorCb(uint16_t mtu, uint8_t packettype,
                                              bt_bdaddr_t *bd_addr) {
  ADK_LOG_NOTICE(LOGTAG "%s src_mtu: %d", __func__, mtu);
  struct CallbackData {
    bt_bdaddr_t bd_addr;
    uint16_t mtu;
  };
  std::shared_ptr<CallbackData> data =
      std::make_shared<CallbackData>(CallbackData{*bd_addr, mtu});
  queueBtCallback([data](void) -> void {

    Device *device = gA2dpSourceService->m_adapter->getDevice(data->bd_addr);
    if (!device) {
      return;
    }

    std::shared_ptr<MediaTransport> transport = device->getTransport();
    if (transport) {
      transport->SetSrcMTU(data->mtu);
    }
  });
}

void A2DPSourceService::registrationVendorCb(bool state) {
  ADK_LOG_NOTICE(LOGTAG "%s", __func__);
}
