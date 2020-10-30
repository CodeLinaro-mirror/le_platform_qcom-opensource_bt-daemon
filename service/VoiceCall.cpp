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

#include "VoiceCall.hpp"
#include "HfpHfService.hpp"
#include "ProfileManager.hpp"
#include "Error.hpp"

#define LOGTAG "VOICE_CALL "

static constexpr const char kVoiceCallInterface[]  = "org.ofono.VoiceCall";
static constexpr const char kCallVolumeInterface[] = "org.ofono.CallVolume";
static constexpr const char kAdapterPath[] = "/org/bluez/hci0";
static constexpr const char kBlueZProfile1Interface[] = "org.bluez.Profile1";

std::map<VoiceCall::CallState, const char*> VoiceCall::m_stateNames = {{VoiceCall::kActive, "Active"},
                                                                       {VoiceCall::kDialling, "Dialling"},
                                                                       {VoiceCall::kAlerting, "Alerting"},
                                                                       {VoiceCall::kIncoming, "Incoming"},
                                                                       {VoiceCall::kDisconnected, "Disconnected"}};

VoiceCall::VoiceCall(HfpHfService *hfpHfService, ProfileManager *profileManager, std::string devicePath) :
                                                                    m_hfpHfService(hfpHfService),
                                                                    m_profileManager(profileManager),
                                                                    m_devicePath(devicePath),
                                                                    m_objVoiceCallPath(devicePath + "/VoiceCall"),
                                                                    m_state(kDisconnected),
                                                                    m_ringtone("OFF"),
                                                                    m_sdbusSlot(nullptr),
                                                                    m_sdbusVolSlot(nullptr) {
  if (!RegisterVoiceCallInterface()) {
    ADK_LOG_ERROR(LOGTAG "Could not register voice call interface");
  }

  if (!RegisterCallVolumeInterface()) {
    ADK_LOG_ERROR(LOGTAG "Could not register call volume interface");
  }

  auto res = sd_bus_emit_object_added(g_sdbus, m_objVoiceCallPath.c_str());
  if (res < 0) {
    ADK_LOG_NOTICE(LOGTAG
                   "object manager failed to signal new object %s: %d - %s\n",
                   m_objVoiceCallPath.c_str(), -res, strerror(-res));
  }
}

VoiceCall::~VoiceCall() {
  ADK_LOG_NOTICE(LOGTAG "%s", __func__);

  sd_bus_emit_object_removed(g_sdbus, m_objVoiceCallPath.c_str());

  if (m_sdbusSlot) {
    sd_bus_slot_unref(m_sdbusSlot);
    m_sdbusSlot = nullptr;
  }

  if (m_sdbusVolSlot) {
    sd_bus_slot_unref(m_sdbusVolSlot);
    m_sdbusVolSlot = nullptr;
  }
}

void VoiceCall::setState(const CallState &state) {
  ADK_LOG_NOTICE(LOGTAG "%s state: %s", __func__, m_stateNames[state]);
  if (m_state == state) {
    return;
  }
  m_state = state;
  sd_bus_emit_properties_changed(g_sdbus, m_objVoiceCallPath.c_str(),kVoiceCallInterface, "State", nullptr);
}

void VoiceCall::setLineId(const std::string &lineId) {
  ADK_LOG_NOTICE(LOGTAG "%s", __func__);
  m_lineIdentification = lineId;
  sd_bus_emit_properties_changed(g_sdbus, m_objVoiceCallPath.c_str(),kVoiceCallInterface, "LineIdentification", nullptr);
}

void VoiceCall::setRingTone(const std::string &ringtone) {
  ADK_LOG_NOTICE(LOGTAG "%s", __func__);
  m_ringtone = ringtone;
  sd_bus_emit_properties_changed(g_sdbus, m_objVoiceCallPath.c_str(),kVoiceCallInterface, "RingTone", nullptr);
}

void VoiceCall::updateSpeakerVolume() {
  ADK_LOG_NOTICE(LOGTAG "%s", __func__);
  sd_bus_emit_properties_changed(g_sdbus, m_objVoiceCallPath.c_str(),kCallVolumeInterface, "SpeakerVolume", nullptr);
}

void VoiceCall::updateMuted() {
  ADK_LOG_NOTICE(LOGTAG "%s", __func__);
  sd_bus_emit_properties_changed(g_sdbus, m_objVoiceCallPath.c_str(),kCallVolumeInterface, "Muted", nullptr);
}

bool VoiceCall::triggerNewConnection(bool wbs) {
  ADK_LOG_NOTICE(LOGTAG "%s -------->\n", __func__);
  sd_bus_message *msg = nullptr;
  sd_bus_error error = SD_BUS_ERROR_NULL;
  const char *selfName;

  auto r = sd_bus_get_unique_name(g_sdbus, &selfName);
  if (r < 0) {
    ADK_LOG_ERROR(LOGTAG " %s Failed to get own name: %d - %s\n", __func__,
                  -r, strerror(-r));
    return false;
  }

  auto hfpHfProf = m_profileManager->getProfile(m_hfpHfService->srvUUID());

 if (hfpHfProf) {
    ADK_LOG_NOTICE(LOGTAG "Hfp Hf profile provided by %s under path %s ",
      hfpHfProf->sender.c_str(), hfpHfProf->path.c_str());

    r = sd_bus_message_new_method_call(g_sdbus, &msg, hfpHfProf->sender.c_str(),
                hfpHfProf->path.c_str(), kBlueZProfile1Interface,
                "NewConnection");
    if (r < 0) {
      ADK_LOG_ERROR(LOGTAG "Failed to create method call message for NewConnection");
    }

    r = sd_bus_message_append(msg, "o", m_devicePath.c_str());
    if (r < 0) {
      ADK_LOG_ERROR(LOGTAG "Failed to append device object path");
    }

    // Passing null fd as part of this implementation as we are using tunnelled data
    r = sd_bus_message_append(msg, "h", 0);
    if (r < 0) {
      ADK_LOG_ERROR(LOGTAG "Failed to append fd to HfpHf profile ");
    }

    // Append properties for the data path being established.
    // These are the following key/value pairs:
    // "Version", 1
    // "wbs", on/off
    uint16_t version = 1;
    int int_value = wbs ? 1 : 0;
    r = sd_bus_message_append(msg, "a{sv}", 2,
         "Version", "q", version,
         "wbs", "b", int_value);
    if (r < 0) {
        ADK_LOG_ERROR(LOGTAG "Failed to append properties\n");
        return r;
    }

    r = sd_bus_call(g_sdbus, msg, 0, &error, NULL);
    if (r < 0) {
      ADK_LOG_ERROR(LOGTAG "Failed to issue NewConnection method call: %s\n",
                    error.message);
    }
  } else {
    ADK_LOG_ERROR(LOGTAG "Application HFP HF capabilities unavailable");
  }

  if (NULL != msg)
        sd_bus_message_unref(msg);
  sd_bus_error_free(&error);

      ADK_LOG_DEBUG(LOGTAG "%s <--------", __func__);
  return true;
}

bool VoiceCall::requestDisconnection() {
  ADK_LOG_NOTICE(LOGTAG "%s -------->\n", __func__);
  sd_bus_message *msg = nullptr;
  sd_bus_error error = SD_BUS_ERROR_NULL;
  const char *selfName;

  auto r = sd_bus_get_unique_name(g_sdbus, &selfName);
  if (r < 0) {
    ADK_LOG_ERROR(LOGTAG " %s Failed to get own name: %d - %s\n", __func__,
                  -r, strerror(-r));
    return false;
  }

  auto hfpHfProf = m_profileManager->getProfile(m_hfpHfService->srvUUID());

 if (hfpHfProf) {
    ADK_LOG_NOTICE(LOGTAG "Hfp Hf profile provided by %s under path %s ",
      hfpHfProf->sender.c_str(), hfpHfProf->path.c_str());

    r = sd_bus_message_new_method_call(g_sdbus, &msg, hfpHfProf->sender.c_str(),
                hfpHfProf->path.c_str(), kBlueZProfile1Interface,
                "RequestDisconnection");
    if (r < 0) {
      ADK_LOG_ERROR(LOGTAG "Failed to create method call message for RequestDisconnection");
    }

    r = sd_bus_message_append(msg, "o", m_devicePath.c_str());
    if (r < 0) {
      ADK_LOG_ERROR(LOGTAG "Failed to append device object path");
    }
    r = sd_bus_call(g_sdbus, msg, 0, &error, NULL);
    if (r < 0) {
      ADK_LOG_ERROR(LOGTAG "Failed to issue RequestDisconnection method call: %s\n",
                    error.message);
    }
  } else {
    ADK_LOG_ERROR(LOGTAG "Application HFP HF capabilities unavailable");
  }

  if (NULL != msg)
        sd_bus_message_unref(msg);
  sd_bus_error_free(&error);

      ADK_LOG_DEBUG(LOGTAG "%s <--------", __func__);
  return true;
}

bool VoiceCall::RegisterVoiceCallInterface() {
  ADK_LOG_NOTICE(LOGTAG "%s", __func__);

  if (!g_sdbus) {
    ADK_LOG_ERROR(LOGTAG " Dbus connection to system bus is not available\n");
    return false;
  }

  static const sd_bus_vtable sSdVoiceCallMethods[] = {
    SD_BUS_VTABLE_START(0),
    SD_BUS_METHOD("Answer", nullptr, nullptr,
                  VoiceCall::sd_answer,
                  SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_METHOD("Hangup", nullptr, nullptr,
                  VoiceCall::sd_hangup,
                  SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_PROPERTY("State", "s", VoiceCall::sd_getState, 0,
                    SD_BUS_VTABLE_PROPERTY_EMITS_CHANGE),
    SD_BUS_PROPERTY("LineIdentification", "s", VoiceCall::sd_getLineId, 0,
                    SD_BUS_VTABLE_PROPERTY_EMITS_CHANGE),
    SD_BUS_PROPERTY("RingTone", "s", VoiceCall::sd_getRingTone, 0,
                    SD_BUS_VTABLE_PROPERTY_EMITS_CHANGE),
    SD_BUS_VTABLE_END};

  int res = sd_bus_add_object_vtable(g_sdbus, &m_sdbusSlot, m_objVoiceCallPath.c_str(),
                                     kVoiceCallInterface, sSdVoiceCallMethods, this);

  if (res < 0) {
    ADK_LOG_ERROR(LOGTAG "interface init failed on path %s: %d - %s\n",
                   kAdapterPath, -res, strerror(-res));
    return false;
  }

  return true;
}

bool VoiceCall::RegisterCallVolumeInterface() {
  ADK_LOG_NOTICE(LOGTAG "%s", __func__);
  if (!g_sdbus) {
    ADK_LOG_ERROR(LOGTAG " Dbus connection to system bus is not available\n");
    return false;
  }

  static const sd_bus_vtable sSdCallVolumeMethods[] = {
    SD_BUS_VTABLE_START(0),
    SD_BUS_WRITABLE_PROPERTY("Muted", "b", VoiceCall::sd_getMuted,
                           VoiceCall::sd_setMuted, 0,
                           SD_BUS_VTABLE_PROPERTY_EMITS_CHANGE),
    SD_BUS_WRITABLE_PROPERTY("SpeakerVolume", "y", VoiceCall::sd_getSpeakerVolume,
                             VoiceCall::sd_setSpeakerVolume,0,
                             SD_BUS_VTABLE_PROPERTY_EMITS_CHANGE),
    SD_BUS_VTABLE_END};

  int res = sd_bus_add_object_vtable(g_sdbus, &m_sdbusVolSlot, m_objVoiceCallPath.c_str(),
                                     kCallVolumeInterface, sSdCallVolumeMethods, this);

  if (res < 0) {
    ADK_LOG_ERROR(LOGTAG "interface init failed on path %s: %d - %s\n",
                   m_objVoiceCallPath.c_str(), -res, strerror(-res));
    return false;
  }

  return true;
}
int VoiceCall::sd_answer(sd_bus_message *m, void *userdata,
                  sd_bus_error *ret_error) {
  ADK_LOG_NOTICE(LOGTAG "%s", __func__);
  VoiceCall *pVoiceCall = static_cast<VoiceCall *>(userdata);

  if (pVoiceCall->m_state == kActive) {
    ADK_LOG_ERROR(LOGTAG "Failed to answer call. Active call in progress");
    return bt_error_in_progress(ret_error);
  }

  if (pVoiceCall->m_state != kIncoming) {
    ADK_LOG_ERROR(LOGTAG "Failed to answer call. No incoming call");
    return bt_error_failed(ret_error);
  }

  if (!pVoiceCall->m_hfpHfService->answer()) {
    ADK_LOG_ERROR(LOGTAG "Failed to answer call. Call to Fluoride failed");
    return bt_error_failed(ret_error);
  }

  return sd_bus_reply_method_return(m, nullptr);
}

int VoiceCall::sd_hangup(sd_bus_message *m, void *userdata,
                  sd_bus_error *ret_error) {
  ADK_LOG_NOTICE(LOGTAG "%s", __func__);
  VoiceCall *pVoiceCall = static_cast<VoiceCall *>(userdata);

  if (pVoiceCall->m_state == kDisconnected) {
    ADK_LOG_ERROR(LOGTAG "Failed to hangup call. Call already disconnected");
    return bt_error_failed(ret_error);
  }
  // Standard also says it can emit an in progress error. Need to implement.
  if (!pVoiceCall->m_hfpHfService->hangup()) {
    ADK_LOG_ERROR(LOGTAG "Failed to answer call. Call to Fluoride failed");
    return bt_error_failed(ret_error);
  }

  return sd_bus_reply_method_return(m, nullptr);
}

int VoiceCall::sd_getState(sd_bus *UNUSED(bus), const char *UNUSED(path),
                         const char *UNUSED(interface), const char *UNUSED(property),
                         sd_bus_message *reply, void *userdata,
                         sd_bus_error *UNUSED(ret_error)) {
  ADK_LOG_NOTICE(LOGTAG "%s", __func__);
  VoiceCall *pVoiceCall = static_cast<VoiceCall *>(userdata);
  return sd_bus_message_append_basic(reply, SD_BUS_TYPE_STRING,
                                     m_stateNames[pVoiceCall->m_state]);
}

int VoiceCall::sd_getLineId(sd_bus *UNUSED(bus), const char *UNUSED(path),
                         const char *UNUSED(interface), const char *UNUSED(property),
                         sd_bus_message *reply, void *userdata,
                         sd_bus_error *UNUSED(ret_error)) {
  ADK_LOG_NOTICE(LOGTAG "%s", __func__);
  VoiceCall *pVoiceCall = static_cast<VoiceCall *>(userdata);
  return sd_bus_message_append_basic(reply, SD_BUS_TYPE_STRING,
                                     pVoiceCall->m_lineIdentification.c_str());
}

int VoiceCall::sd_getRingTone(sd_bus *UNUSED(bus), const char *UNUSED(path),
                         const char *UNUSED(interface), const char *UNUSED(property),
                         sd_bus_message *reply, void *userdata,
                         sd_bus_error *UNUSED(ret_error)) {
  ADK_LOG_NOTICE(LOGTAG "%s", __func__);
  VoiceCall *pVoiceCall = static_cast<VoiceCall *>(userdata);
  return sd_bus_message_append_basic(reply, SD_BUS_TYPE_STRING,
                                     pVoiceCall->m_ringtone.c_str());
}

int VoiceCall::sd_getMuted(sd_bus *UNUSED(bus), const char *UNUSED(path),
                         const char *UNUSED(interface), const char *UNUSED(property),
                         sd_bus_message *reply, void *userdata,
                         sd_bus_error *ret_error) {
  ADK_LOG_NOTICE(LOGTAG "%s", __func__);
  VoiceCall *pVoiceCall = static_cast<VoiceCall *>(userdata);

  if(!pVoiceCall->m_hfpHfService) {
    ADK_LOG_ERROR(LOGTAG "HFP HF service not available.");
    return bt_error_failed(ret_error);
  }

  return sd_bus_message_append(reply, TYPE_TO_STR<SD_BUS_TYPE_BOOLEAN>::value,
                               pVoiceCall->m_hfpHfService->getMute());
}

int VoiceCall::sd_setMuted(sd_bus *UNUSED(bus), const char *UNUSED(path),
                         const char *UNUSED(interface), const char *UNUSED(property),
                         sd_bus_message *value, void *userdata,
                         sd_bus_error *ret_error) {
  ADK_LOG_NOTICE(LOGTAG "%s", __func__);
  VoiceCall *pVoiceCall = static_cast<VoiceCall *>(userdata);

  int mute;
  if(!pVoiceCall->m_hfpHfService) {
    ADK_LOG_ERROR(LOGTAG "HFP HF service not available.");
    return bt_error_failed(ret_error);
  }
  int res = sd_bus_message_read_basic(value, SD_BUS_TYPE_BOOLEAN, &mute);
  if (res < 0) {
    return bt_error_invalid_args(ret_error);
  }
  if (!pVoiceCall->m_hfpHfService->setMute((mute == 1))) {
    ADK_LOG_ERROR(LOGTAG "Failed to set speaker volume. Error calling BT stack");
    return bt_error_failed(ret_error);
  }
  return sd_bus_reply_method_return(value, nullptr);
}

int VoiceCall::sd_getSpeakerVolume(sd_bus *UNUSED(bus), const char *UNUSED(path),
                         const char *UNUSED(interface), const char *UNUSED(property),
                         sd_bus_message *reply, void *userdata,
                         sd_bus_error *ret_error) {
  ADK_LOG_NOTICE(LOGTAG "%s", __func__);
  VoiceCall *pVoiceCall = static_cast<VoiceCall *>(userdata);

  if(!pVoiceCall->m_hfpHfService) {
    ADK_LOG_ERROR(LOGTAG "HFP HF service not available.");
    return bt_error_failed(ret_error);
  }

  return sd_bus_message_append(reply, TYPE_TO_STR<SD_BUS_TYPE_BYTE>::value, pVoiceCall->m_hfpHfService->getSpeakerVolume());
}

int VoiceCall::sd_setSpeakerVolume(sd_bus *UNUSED(bus), const char *UNUSED(path),
                         const char *UNUSED(interface), const char *UNUSED(property),
                         sd_bus_message *value, void *userdata,
                         sd_bus_error *ret_error) {
  ADK_LOG_NOTICE(LOGTAG "%s", __func__);
  VoiceCall *pVoiceCall = static_cast<VoiceCall *>(userdata);

  uint8_t speakerVolume;
  if(!pVoiceCall->m_hfpHfService) {
    ADK_LOG_ERROR(LOGTAG "HFP HF service not available.");
    return bt_error_failed(ret_error);
  }
  int res = sd_bus_message_read_basic(value, SD_BUS_TYPE_BYTE, &speakerVolume);
  if (res < 0) {
    return bt_error_invalid_args(ret_error);
  }

  const uint8_t maxOfonoVolume = 100;
  if (speakerVolume > maxOfonoVolume) {
    ADK_LOG_ERROR(LOGTAG "Invalid volume level %d. Valid level between 0 and 100", speakerVolume);
    return bt_error_invalid_args(ret_error);
  }

  if (!pVoiceCall->m_hfpHfService->setSpeakerVolume(speakerVolume)) {
    ADK_LOG_ERROR(LOGTAG "Failed to set speaker volume. Error calling BT stack");
    return bt_error_failed(ret_error);
  }

  pVoiceCall->updateSpeakerVolume();

  return sd_bus_reply_method_return(value, nullptr);
}
