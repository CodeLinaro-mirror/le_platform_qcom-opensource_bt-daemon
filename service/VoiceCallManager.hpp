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

#ifndef VOICE_CALL_MANAGER_H
#define VOICE_CALL_MANAGER_H

#include "HfpHfService.hpp"
#include "VoiceCall.hpp"

#include <map>
#include <memory>

class ProfileManager;

class VoiceCallManager {
public:
  VoiceCallManager(ProfileManager *profileManager);
  ~VoiceCallManager();

  void updateAdapterServices(HfpHfService *hfpHfService) {
    m_hfpHfService = hfpHfService;
  }

  void startVoiceCall(const bt_bdaddr_t bdAddr, const std::string &objPath);
  void stopVoiceCall(const bt_bdaddr_t bdAddr);
  VoiceCall* getVoiceCall(const bt_bdaddr_t bdAddr);

private:
  bool registerVoiceCallMgrInterface();

  // Internal DBus method for VoiceCallMgr Service
  static int sd_dial(sd_bus_message *m,
                     void *userdata,
                     sd_bus_error *ret_error);

  HfpHfService *m_hfpHfService;
  ProfileManager *m_profileManager;
  sd_bus_slot *m_sdbusSlot;
  std::map<bt_bdaddr_t, std::unique_ptr<VoiceCall>> m_voiceCalls;
};

#endif  // VOICE_CALL_MANAGER_H
