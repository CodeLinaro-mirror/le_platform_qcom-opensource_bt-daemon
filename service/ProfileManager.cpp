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

#include "ProfileManager.hpp"
#include "Device.hpp"
#include "Error.hpp"

#define LOGTAG "PROFILE_MANAGER "
#define PROFILE_MANAGER_INTERFACE "org.bluez.ProfileManager1"
#define PROFILE_INTERFACE "org.bluez.Profile1"
#define PROFILE_MANAGER_PATH "/org/bluez"

#define SD_BUS_PROPERTY_INTERFACE "org.freedesktop.DBus.Properties"


ProfileManager::ProfileManager()
    : m_hfpHfService(nullptr),
      m_sdbusSlot(nullptr) {
  ADK_LOG_NOTICE(LOGTAG "%s\n", __func__);
  if (!registerProfileMgrInterface()) {
    ADK_LOG_ERROR(LOGTAG "Could not register ProfileManager1 Interface\n");
  }
}

ProfileManager::~ProfileManager() {
  ADK_LOG_NOTICE(LOGTAG "%s\n", __func__);
  unregisterProfileMgrInterface();
}

int ProfileManager::sd_profileExit(sd_bus_track *UNUSED(track), void *userdata) {
  Profile *profile = static_cast<Profile *>(userdata);
  ADK_LOG_NOTICE(LOGTAG "%s Profile exited: sender=%s path=%s", __func__,
                 profile->sender.c_str(), profile->path.c_str());

  // Remove this profile from the database
  if (!profile->profMgr->removeProfile(profile->path)) {
    ADK_LOG_ERROR(LOGTAG "Failed to remove profile!!!\n");
  }
  return 0;
}

bool ProfileManager::registerProfileMgrInterface() {
  ADK_LOG_NOTICE(LOGTAG "%s\n", __func__);

  if (!g_sdbus) {
    ADK_LOG_ERROR(LOGTAG "Dbus connection to system bus is not available\n");
    return false;
  }

  // Create a DBus interface for the ProfileManager1 functionalities
  static const sd_bus_vtable sSdProfileMgrMethods[] = {
      SD_BUS_VTABLE_START(0),
      SD_BUS_METHOD("RegisterProfile", "osa{sv}", nullptr,
                    ProfileManager::sd_registerProfile,
                    SD_BUS_VTABLE_UNPRIVILEGED),
      SD_BUS_METHOD("UnregisterProfile", "o", nullptr,
                    ProfileManager::sd_unregisterProfile,
                    SD_BUS_VTABLE_UNPRIVILEGED),
      SD_BUS_VTABLE_END};

  int res = sd_bus_add_object_vtable(g_sdbus, &m_sdbusSlot, PROFILE_MANAGER_PATH,
                                     PROFILE_MANAGER_INTERFACE, sSdProfileMgrMethods, this);
  if (res < 0) {
    ADK_LOG_NOTICE(LOGTAG "interface init failed on path %s: %d - %s\n",
                   PROFILE_MANAGER_PATH, -res, strerror(-res));
    return false;
  }
  return true;
}

void ProfileManager::unregisterProfileMgrInterface() {
  ADK_LOG_NOTICE(LOGTAG "%s\n", __func__);
  sd_bus_slot_unref(m_sdbusSlot);
  m_sdbusSlot = nullptr;
}


Profile* ProfileManager::getProfile(const std::string &profUUID) {
  ADK_LOG_NOTICE(LOGTAG "%s %s %d\n", __func__, profUUID.c_str(), m_ProfilesList.size());
  // This will iterate the database of available registered profiles searching for the requested profile
  if (!profUUID.empty()) {
    for (const auto &profile : m_ProfilesList) {
      if (profile->uuid.compare(profUUID) == 0) {
        return profile.get();
      }
    }
  }
  return nullptr;
}

bool ProfileManager::removeProfile(const std::string &path) {
  ADK_LOG_NOTICE(LOGTAG "%s %s %d\n", __func__, path.c_str(), m_ProfilesList.size());
  if (!path.empty()) {
    for (auto iter = m_ProfilesList.begin(); iter != m_ProfilesList.end(); ++iter) {
      if ((*iter)->path.compare(path) == 0) {
        sd_bus_track_unref((*iter)->sd_watch);
        (*iter)->sd_watch = nullptr;
        m_ProfilesList.erase(iter);
        return true;
      }
    }
  }
  return false;
}

int ProfileManager::sd_registerProfile(sd_bus_message *m, void *userdata,
                                      sd_bus_error *ret_error) {
  ADK_LOG_NOTICE(LOGTAG "%s\n", __func__);

  const char *path, *uuid;
  ProfileManager *pPM = static_cast<ProfileManager *>(userdata);
  auto profile = std::unique_ptr<Profile>(new Profile());
  profile->sender = sd_bus_message_get_sender(m);

  int res = sd_bus_track_new(g_sdbus, &(profile->sd_watch),
                             ProfileManager::sd_profileExit, profile.get());
  if (res < 0) {
    ADK_LOG_ERROR(LOGTAG "Failed to create Profile tracker: %d - %s\n", -res,
                  strerror(-res));
    return bt_error_failed(ret_error);
  }
  res = sd_bus_track_add_name(profile->sd_watch, profile->sender.c_str());
  if (res < 0) {
    ADK_LOG_ERROR(LOGTAG "Failed to track Profile sender name: %d - %s\n", -res,
                  strerror(-res));
    return bt_error_failed(ret_error);
  }

  res = sd_bus_message_read_basic(m, SD_BUS_TYPE_OBJECT_PATH, &path);
  if (res < 0) {
    ADK_LOG_NOTICE(LOGTAG "Invalid args\n");
    return bt_error_invalid_args(ret_error);
  }

  int r = sd_bus_message_read_basic(m, 's', &uuid);
  if (r < 0) {
    ADK_LOG_ERROR(LOGTAG "Profile registration parsing err: %s\n", strerror(-r));
    return bt_error_invalid_args(ret_error);
  }

  ADK_LOG_NOTICE(LOGTAG "%s %s %s\n", __func__, path, uuid);
  profile->path = path;
  profile->uuid = uuid;
  profile->profMgr = pPM;
  pPM->m_ProfilesList.push_back(std::move(profile));
  return sd_bus_reply_method_return(m, nullptr);
}

int ProfileManager::sd_unregisterProfile(sd_bus_message *m, void *userdata,
                                        sd_bus_error *ret_error) {
  ADK_LOG_NOTICE(LOGTAG "%s\n", __func__);
  const char *path;
  ProfileManager *pPM = static_cast<ProfileManager *>(userdata);

  int res = sd_bus_message_read_basic(m, SD_BUS_TYPE_OBJECT_PATH, &path);
  if (res < 0) {
    return bt_error_invalid_args(ret_error);
  }

  if (!pPM->removeProfile(path)) {
        ADK_LOG_ERROR(LOGTAG "Fail to remove profile - Profile not found in the database!\n");
  }
  return sd_bus_reply_method_return(m, nullptr);
}
