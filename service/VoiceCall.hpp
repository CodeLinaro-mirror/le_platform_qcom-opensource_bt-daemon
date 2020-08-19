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

#ifndef VOICE_CALL_H
#define VOICE_CALL_H

#include <map>

#include "Sdbus.hpp"

class HfpHfService;
class ProfileManager;

class VoiceCall {
public:
  enum CallState { kActive, kDialling, kAlerting, kIncoming, kDisconnected };

  VoiceCall(HfpHfService *hfpHfService, ProfileManager *profileManager, std::string devicePath);
  ~VoiceCall();

  void setState(const CallState &state);
  void setLineId(const std::string &lineId);
  void setRingTone(const std::string &ringtone);
  void updateSpeakerVolume();
  void updateMuted();
  bool triggerNewConnection(bool wbs);
  bool requestDisconnection();

private:
  bool RegisterVoiceCallInterface();
  bool RegisterCallVolumeInterface();

  // Internal DBus methods for VoiceCall Service
  static int sd_answer(sd_bus_message *m, void *userdata,
                       sd_bus_error *ret_error);

  static int sd_hangup(sd_bus_message *m, void *userdata,
                       sd_bus_error *ret_error);

  static int sd_getState(sd_bus *bus, const char *path,
                         const char *interface, const char *property,
                         sd_bus_message *reply, void *userdata,
                         sd_bus_error *ret_error);
  static int sd_getLineId(sd_bus *bus, const char *path,
                         const char *interface, const char *property,
                         sd_bus_message *reply, void *userdata,
                         sd_bus_error *ret_error);
  static int sd_getRingTone(sd_bus *bus, const char *path,
                            const char *interface, const char *property,
                            sd_bus_message *reply, void *userdata,
                            sd_bus_error *ret_error);
  static int sd_getMuted(sd_bus *bus, const char *path,
                         const char *interface, const char *property,
                         sd_bus_message *reply, void *userdata,
                         sd_bus_error *ret_error);
  static int sd_setMuted(sd_bus *bus, const char *path,
                         const char *interface, const char *property,
                         sd_bus_message *value, void *userdata,
                         sd_bus_error *ret_error);
  static int sd_getSpeakerVolume(sd_bus *bus, const char *path,
                                 const char *interface, const char *property,
                                 sd_bus_message *reply, void *userdata,
                                 sd_bus_error *ret_error);
  static int sd_setSpeakerVolume(sd_bus *bus, const char *path,
                                 const char *interface, const char *property,
                                 sd_bus_message *value, void *userdata,
                                 sd_bus_error *ret_error);

  static std::map<CallState, const char*> m_stateNames;

  HfpHfService *m_hfpHfService;
  ProfileManager *m_profileManager;
  std::string m_devicePath;
  std::string m_objVoiceCallPath;
  CallState m_state;
  std::string m_ringtone;
  std::string m_lineIdentification;
  sd_bus_slot *m_sdbusSlot;
  sd_bus_slot *m_sdbusVolSlot;
};

#endif  // VOICE_CALL_H
