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

#ifndef A2DPSINKSERVICE_HPP
#define A2DPSINKSERVICE_HPP

#include <sys/types.h>

#include <hardware/bluetooth.h>
#include <hardware/bt_av.h>
#include <hardware/bt_av_vendor.h>

#include <vector>

#include "MediaTransport.hpp"
#include "ProfileService.hpp"

class A2DPSinkService final : public A2dpProfileService {
 public:
  static constexpr const char *REMOTE_UUID =
      "0000110a-0000-1000-8000-00805f9b34fb";  // aka A2DP Source
  static constexpr const char *LOCAL_UUID =
      "0000110b-0000-1000-8000-00805f9b34fb";  // aka A2DP Sink

  A2DPSinkService(Adapter *pAdapter);
  ~A2DPSinkService();

  // From A2dpProfileService
  void enableService();
  void disableService();
  bool connect(bt_bdaddr_t *devAddr);
  bool disconnect(bt_bdaddr_t *devAddr);
  int serviceProcessData(void *data);
  bool addCodec(const btav_codec_configuration_t &codec);
  void updateSupportedCodecs();

  void updateDelay(uint16_t delay);

  // Fluoride callbacks
  static void connectionStateCb(const RawAddress &bd_addr,
                                btav_connection_state_t state);
  static void audioStateCb(const RawAddress &bd_addr, btav_audio_state_t state);
  static void audioConfigCb(const RawAddress &bd_addr, uint32_t sample_rate,
                            uint8_t channel_count);

  // Fluoride Vendor callbacks
  static void audioFocusRequestVendorCb(bt_bdaddr_t *bd_addr);
  static void audioCodecConfigVendorCb(bt_bdaddr_t *bd_addr,
                                       uint16_t codec_type,
                                       btav_codec_config_t codec_config);
  static void audioDataReadVendorCb(bt_bdaddr_t *bd_addr);
  static void registrationVendorCb(bool state);

 private:
  static A2DPSinkService *gA2dpSinkService;
  btav_sink_interface_t *m_btA2dpSinkIF;
  btav_sink_vendor_interface_t *m_btA2dpSinkVendorIF;
  std::vector<btav_codec_configuration_t> m_codecList;
};

#endif  // A2DPSINKSERVICE_HPP
