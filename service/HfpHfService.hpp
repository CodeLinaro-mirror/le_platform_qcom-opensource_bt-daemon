/*
Copyright (c) 2020, The Linux Foundation. All rights reserved.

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

#ifndef HFPHFSERVICE_HPP
#define HFPHFSERVICE_HPP

#include <hardware/bluetooth.h>
#include <hardware/bt_hf_client.h>

#include "ProfileService.hpp"

class VoiceCallManager;

class HfpHfService : public ProfileService {
public:
  enum DeviceState { kDisconnected, kPending, kConnected };

  static constexpr const char *REMOTE_UUID =
      "0000111f-0000-1000-8000-00805f9b34fb";  // aka HFP Gateway (AG)
  static constexpr const char *LOCAL_UUID =
      "0000111e-0000-1000-8000-00805f9b34fb";  // aka HFP Handsfree unit (HF)

  HfpHfService(Adapter *pAdapter, VoiceCallManager *pVCMgr);
  ~HfpHfService() override;

  // From ProfileService
  void enableService() final;
  void disableService() final;
  bool connect(bt_bdaddr_t *devAddr) final;
  bool disconnect(bt_bdaddr_t *devAddr) final;
  bool isConnectable() final { return true; }

  DeviceState getDeviceState() const { return m_deviceState; }
  Device* getConnectedDevice();

  bool dial(const std::string &phoneNumber);
  bool answer();
  bool hangup();
  bool setSpeakerVolume(uint8_t volume);
  uint8_t getSpeakerVolume() const { return m_speakerVolume; }
  bool setMute(bool mute);
  bool getMute() const { return m_muted; }

  // Fluoride callbacks
  static void connectionStateCb(const bt_bdaddr_t* bd_addr,
                    bthf_client_connection_state_t state,
                    unsigned int peer_feat,
                    unsigned chld_feat);
  static void audioStateCb(const bt_bdaddr_t* bd_addr,
                           bthf_client_audio_state_t state);
  static void callCb(const bt_bdaddr_t* bd_addr,
                     bthf_client_call_t state);
  static void callsetupCb(const bt_bdaddr_t* bd_addr,
                          bthf_client_callsetup_t state);
  static void clipCb(const bt_bdaddr_t* bd_addr,
                     const char *number);
  static void volumeChangeCb(const bt_bdaddr_t* bd_addr,
                             bthf_client_volume_type_t type,
                             int volume);
  static void cmdCompleteCb(const bt_bdaddr_t* bd_addr,
                            bthf_client_cmd_complete_t type,
                            int cme);
  static void ringIndicationCb(const bt_bdaddr_t* bd_addr);

private:
  void setDeviceForService(DeviceState deviceState, bt_bdaddr_t devAddr) {
    m_deviceState = deviceState;
    m_connectedDevAddr = devAddr;
  }

  static HfpHfService *gHfpHfService;

  const bthf_client_interface_t *m_hfpClientInterface;
  DeviceState m_deviceState;
  bt_bdaddr_t m_connectedDevAddr;
  std::string m_phoneNumber;
  VoiceCallManager* m_voiceCallManager;
  uint8_t m_speakerVolume;
  uint8_t m_micVolume;
  bool m_muted;
};

#endif  // HFPHFSERVICE_HPP
