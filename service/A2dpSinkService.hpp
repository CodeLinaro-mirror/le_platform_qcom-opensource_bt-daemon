/*
Copyright (c) 2016-2021, The Linux Foundation. All rights reserved.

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

#include <hardware/bt_av.h>
#include <hardware/bt_av_vendor.h>
#include <vector>

#include "ProfileService.hpp"

class A2dpSinkService : public A2dpProfileService {
 public:
  static constexpr const char *REMOTE_UUID =
      "0000110a-0000-1000-8000-00805f9b34fb";  // aka A2DP Source
  static constexpr const char *LOCAL_UUID =
      "0000110b-0000-1000-8000-00805f9b34fb";  // aka A2DP Sink

  virtual ~A2dpSinkService();

  // From A2dpProfileService
  void enableService() override = 0;
  void disableService() override;
  bool connect(bt_bdaddr_t *devAddr) final;
  bool disconnect(bt_bdaddr_t *devAddr) final;
  bool addSupportedCodec(const btav_codec_configuration_t &codec) final;
  bool removeSupportedCodec(const btav_codec_configuration_t &codec) final;

  bool forcePreferredCodecList(btav_codec_configuration_t *codec, uint8_t num_codec_configs);

  // Propagate updateDelay changes to remote device
  void updateDelay(uint16_t delay); // in 1/10ms units
  void updateAptxAdLatencyRange(uint32_t min, uint32_t max);

 protected:
  explicit A2dpSinkService(Adapter *pAdapter);

  void setScmstCp(const RawAddress& bd_addr, uint8_t cpHeader);

   // Interfaces to Fluoride stack
  btav_sink_interface_t *m_btA2dpSinkIF;
  btav_sink_vendor_interface_t *m_btA2dpSinkVendorIF;

 private:
  void updateSupportedCodecs();

  // list of codec configs supported by the endpoints associated to this service
  std::vector<btav_codec_configuration_t> m_codecList;
};

#endif  // A2DPSINKSERVICE_HPP
