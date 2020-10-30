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

#ifndef PROFILEMANAGER_HPP
#define PROFILEMANAGER_HPP

#include <vector>
#include <memory>

#include "Sdbus.hpp"
#include "HfpHfService.hpp"

class Device;
struct Profile;

class ProfileManager {
  public:
    ProfileManager();
    ~ProfileManager();

    void updateAdapterServices(HfpHfService *hfpService) { m_hfpHfService = hfpService; };

    Profile* getProfile(const std::string& profUUID);

  private:
    // Internal DBus methods for ProfileManager Service
    static int sd_registerProfile(sd_bus_message *m,
                                  void *userdata,
                                  sd_bus_error *ret_error);
    static int sd_unregisterProfile(sd_bus_message *m,
                                    void *userdata,
                                    sd_bus_error *ret_error);
    static int sd_profileExit(sd_bus_track *UNUSED(track),
                              void *userdata);

    bool registerProfileMgrInterface();
    void unregisterProfileMgrInterface();
    bool removeProfile(const std::string &path);

    HfpHfService *m_hfpHfService;
    sd_bus_slot *m_sdbusSlot;

    // Database for available registered profiles
    std::vector<std::unique_ptr<Profile>> m_ProfilesList;
};

struct Profile {
  std::string uuid;
  std::string path;
  std::string sender;
  sd_bus_track *sd_watch;
  ProfileManager *profMgr;
};

#endif  // PROFILEMANAGER_HPP
