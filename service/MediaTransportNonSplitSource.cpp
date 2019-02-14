/*
Copyright (c) 2019, The Linux Foundation. All rights reserved.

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

#include "MediaTransportNonSplitSource.hpp"

#include "Device.hpp"
#include "A2dpSourceService.hpp"

#define LOGTAG "MEDIA_TRANSPORT_NONSPLIT_SOURCE "

// Timer to push data from Fluoride stack in millisecs
#define DATA_SOURCE_TIMER_DURATION (20 * 1000ull)  // 20ms


MediaTransportNonSplitSource::MediaTransportNonSplitSource(Device *pDevice,
                                                           A2dpProfileService *pService,
                                                           uint16_t codec)
    : MediaTransportNonSplit(pDevice, pService, codec){
  ADK_LOG_NOTICE(LOGTAG "%s\n", __func__);
}

bool MediaTransportNonSplitSource::mediaTransportInit(
                                     const btav_a2dp_codec_config_t &a2dp_codec_config) {
  ADK_LOG_NOTICE(LOGTAG "%s %s\n", __func__, a2dp_codec_config.ToString().c_str());

  btav_codec_config_t codec_config;

  switch (a2dp_codec_config.codec_type) {
    case BTAV_A2DP_CODEC_INDEX_SOURCE_SBC:
      codec() = A2DP_SINK_AUDIO_CODEC_SBC;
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
      codec() = A2DP_SINK_AUDIO_CODEC_APTX;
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

  timerDuration() = DATA_SOURCE_TIMER_DURATION;
  return MediaTransportNonSplit::mediaTransportInit(codec_config);
}

void MediaTransportNonSplitSource::doStartMediaTransport() {
  ADK_LOG_NOTICE(LOGTAG "%s\n", __func__);
  MediaTransportNonSplit::startMediaTransport(POLLIN);
}

bool MediaTransportNonSplitSource::doSetMTUs() {
  dataBuffer().resize(iMtu());
  return true;
}

void MediaTransportNonSplitSource::processData() {
  if (pthread_mutex_trylock(&processDataMutex())) {
    ADK_LOG_ERROR(LOGTAG "  -->%s Waiting for processData to complete\n", __func__);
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
    if (m_pollFds[kStopFd].revents & POLLIN) {
      ADK_LOG_NOTICE(LOGTAG
                     "  %s: Transport Stop signalled, abort read\n",
                     __func__);
      // Make sure eventfd is reset (read from it) so this event doesn't
      // re-trigger next time the loop starts up
      eventfd_t event;
      if (eventfd_read(transportStopFd(), &event) < 0) {
        ADK_LOG_WARNING(LOGTAG "  %s: Unable to read from eventfd: %s\n",
                        __func__, strerror(errno));
      }
      break;
    } else if (m_pollFds[kStopFd].revents) {
      // Some poll error occurred, exit cleanly in any case
      ADK_LOG_WARNING("  %s: Poll error on eventfd: %d",
                      m_pollFds[kStopFd].revents);
      break;
    }

    // case for Reading (Source)
    if (!(m_pollFds[kSocketServiceFd].revents & POLLIN)) {
      // ADK_LOG_INFO(LOGTAG "  %s: App endpoint not ready for reading\n", __func__);
      break;
     }

    TransportBuffer transportBuffer;
    transportBuffer.buffer = dataBuffer().data();
    transportBuffer.size = dataBuffer().size();
     transportBuffer.codec = getCodec();

    // Proceed to Read from FD
    uint32_t nBytesRead =
        read(m_pollFds[kSocketServiceFd].fd, (void *)transportBuffer.buffer,
             transportBuffer.size);

    // TODO: review line below
    // if (errno == EINTR) continue;
    if (nBytesRead <= 0) {
      ADK_LOG_NOTICE(LOGTAG "  %s: Error Reading from FD %d Bytes\n",
                    __func__, nBytesRead);
      // Disconnect A2DP as the endpoint is unable to provide
      bt_bdaddr_t bdAddr = getDevice()->getDeviceAddr();
      getService()->disconnect(&bdAddr);
      break;
    }

    // Feed Data to Service
    if (nBytesRead > 0) {
      int ret = getService()->serviceProcessData(&transportBuffer);
      // ADK_LOG_DEBUG(
      //     LOGTAG " -- ret from  btav_send_encoded_data_vendor: %d\n", ret);
    }
  }

  pthread_mutex_unlock(&processDataMutex());
}
