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

#include "VoiceCallManager.hpp"
#include "Error.hpp"
#include "Sdbus.hpp"

#define LOGTAG "VOICE_CALL_MANAGER "

static constexpr const char kVoiceCallMgrInterface[] = "org.ofono.VoiceCallManager";
static constexpr const char kAdapterPath[] = "/org/bluez/hci0";
static constexpr const char kHfpHfProfilePath[] = "/Profiles/HFP/HF";


VoiceCallManager::VoiceCallManager(ProfileManager *profileManager) : m_hfpHfService(nullptr),
                                                                     m_profileManager(profileManager),
                                                                     m_sdbusSlot(nullptr) {
  if (!registerVoiceCallMgrInterface()) {
    ADK_LOG_ERROR(LOGTAG " Could not register voice call manager interface\n");
  }
}

VoiceCallManager::~VoiceCallManager() {
  if (m_sdbusSlot) {
    sd_bus_slot_unref(m_sdbusSlot);
    m_sdbusSlot = nullptr;
  }
}

bool VoiceCallManager::registerVoiceCallMgrInterface() {
  ADK_LOG_NOTICE(LOGTAG "%s\n", __func__);

  if (!g_sdbus) {
    ADK_LOG_ERROR(LOGTAG " Dbus connection to system bus is not available\n");
    return false;
  }

  static const sd_bus_vtable sSdVoiceCallMgrMethods[] = {
    SD_BUS_VTABLE_START(0),
    SD_BUS_METHOD("Dial", "s", nullptr,
                  VoiceCallManager::sd_dial,
                  SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_VTABLE_END};

  int res = sd_bus_add_object_vtable(g_sdbus, &m_sdbusSlot, kAdapterPath,
                                     kVoiceCallMgrInterface, sSdVoiceCallMgrMethods, this);

  if (res < 0) {
    ADK_LOG_ERROR(LOGTAG "interface init failed on path %s: %d - %s\n",
                   kAdapterPath, -res, strerror(-res));
    return false;
  }

  return true;
}

int VoiceCallManager::sd_dial(sd_bus_message *m, void *userdata,
                              sd_bus_error *ret_error) {
  ADK_LOG_NOTICE(LOGTAG "%s\n", __func__);

  VoiceCallManager *pVoiceCallMgr = static_cast<VoiceCallManager*>(userdata);

  if (!pVoiceCallMgr->m_hfpHfService) {
    ADK_LOG_ERROR(LOGTAG "%s No HFP HF service available\n", __func__);
    return bt_error_failed(ret_error);
  }

  const char *phoneNumber;

  int res = sd_bus_message_read_basic(m, SD_BUS_TYPE_STRING, &phoneNumber);
  if (res < 0) {
    return res;
  }

  if (!pVoiceCallMgr->m_hfpHfService->dial(phoneNumber)) {
    ADK_LOG_ERROR(LOGTAG "%s Failed to dial %s\n", __func__, phoneNumber);
    return bt_error_failed(ret_error);
  }

  return sd_bus_reply_method_return(m, nullptr);
}

void VoiceCallManager::startVoiceCall(const bt_bdaddr_t bdAddr, const std::string &objPath) {
  ADK_LOG_NOTICE("%s", __func__);

  if (m_voiceCalls.find(bdAddr) != m_voiceCalls.end())
  {
    ADK_LOG_ERROR(LOGTAG "VoiceCall for %s already exists", bdAddr.ToString().c_str());
    return;
  }

  const auto [newVoiceCall, Success] = m_voiceCalls.insert({bdAddr, std::unique_ptr<VoiceCall>( new VoiceCall(m_hfpHfService,
                                                                                                              m_profileManager,
                                                                                                              objPath))});

  if (!Success) {
    ADK_LOG_ERROR(LOGTAG "Failed to add VoiceCall for %s to database", bdAddr.ToString().c_str());
  }
}

void VoiceCallManager::stopVoiceCall(const bt_bdaddr_t bdAddr) {
  ADK_LOG_NOTICE("%s", __func__);

  m_voiceCalls.erase(bdAddr);
}

VoiceCall* VoiceCallManager::getVoiceCall(const bt_bdaddr_t bdAddr) {
  ADK_LOG_NOTICE("%s", __func__);
  const auto &vc = m_voiceCalls.find(bdAddr);
  return (vc == m_voiceCalls.end()) ? nullptr : vc->second.get();
}
