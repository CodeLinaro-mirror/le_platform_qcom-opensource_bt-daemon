/*
Copyright (c) 2016-2019, The Linux Foundation. All rights reserved.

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

#include "AvrcpTGService.hpp"

#include <signal.h>
#include <sys/types.h>
#include <unistd.h>

#include <list>
#include <map>

#include "Adapter.hpp"
#include "Common.hpp"
#include "Sdbus.hpp"

#define LOGTAG "AvrcpTG "

static btrc_callbacks_t sAvrcpTargetCbs = {
    sizeof(sAvrcpTargetCbs),
    AvrcpTGService::avrcpTgRcfeaturesCb,
    AvrcpTGService::avrcpTgGetplaystatusCb,
    AvrcpTGService::avrcpTgListplayerappAttrCb,
    AvrcpTGService::avrcpTgListplayerappValuesCb,
    AvrcpTGService::avrcpTgGetplayerappValueCb,
    nullptr,
    nullptr,
    AvrcpTGService::avrcpTgSetplayerappValueCb,
    AvrcpTGService::avrcpTgGetelemattrCb,
    AvrcpTGService::avrcpTgRegnotiCb,
    AvrcpTGService::avrcpTgVolchangedCb,
    AvrcpTGService::avrcpTgPassthroughCmdCb,  // impl
    AvrcpTGService::avrcpTgSetaddrplayerCmdCb,
    AvrcpTGService::avrcpTgSetbrowsedplayerCmdCb,
    AvrcpTGService::avrcpTgGetfolderitemsCmdCb,
    AvrcpTGService::avrcpTgChangePathCb,
    AvrcpTGService::avrcpTgGetItemAttrCb,
    AvrcpTGService::avrcpTgPlayItemCb,
    nullptr,
    nullptr,
    AvrcpTGService::avrcpTgAddToNowPlayingCb,
    AvrcpTGService::avrcpTgConnectionStateCb,  // impl
};

AvrcpTGService *AvrcpTGService::gAvrcpTGService = nullptr;

AvrcpTGService::AvrcpTGService(Adapter *pAdapter)
    : AvrcpProfileService(pAdapter, LOCAL_UUID, REMOTE_UUID),
      m_btAvrcpIF(nullptr),
      m_btAvrcpVendorIF(nullptr) {
  ADK_LOG_NOTICE(LOGTAG "%s\n", __func__);
  gAvrcpTGService = this;
}

AvrcpTGService::~AvrcpTGService() {
  ADK_LOG_NOTICE(LOGTAG "%s\n", __func__);
  disableService();
  gAvrcpTGService = nullptr;
}

void AvrcpTGService::enableService(void) {
  ADK_LOG_NOTICE(LOGTAG "%s\n", __func__);
  const bt_interface_t *pBtIf = getAdapter()->getBtInterface();
  if (!pBtIf) {
    return;
  }
  // AVRCP TG Initialization
  m_btAvrcpIF =
      (btrc_interface_t *)pBtIf->get_profile_interface(BT_PROFILE_AV_RC_ID);
  if (!m_btAvrcpIF) {
    return;
  }

  serviceState() = State::kInitialized;

  if (m_btAvrcpIF->init(&sAvrcpTargetCbs) == BT_STATUS_SUCCESS) {
    ADK_LOG_NOTICE(LOGTAG " enableService int ctrl Success \n");
  }

  serviceState() = State::kRunning;
  ADK_LOG_NOTICE(LOGTAG " enableService Avrcp Success \n");
}

void AvrcpTGService::disableService(void) {
  ADK_LOG_NOTICE(LOGTAG "%s\n", __func__);

  if (m_btAvrcpIF) {
    m_btAvrcpIF->cleanup();
    m_btAvrcpIF = nullptr;
  }
  if (m_btAvrcpVendorIF) {
    m_btAvrcpVendorIF->cleanup_vendor();
    m_btAvrcpVendorIF = nullptr;
  }

  while (!m_AvrcpDevices.empty()) {
    Device *dev = m_AvrcpDevices.begin()->second;
    m_AvrcpDevices.erase(
        m_AvrcpDevices
            .begin());  // TODO: check that we are not leaking a Device
  }

  serviceState() = State::kStopped;
}

bool AvrcpTGService::setVolume(uint8_t volume) {
  if (m_btAvrcpIF) {
    return (m_btAvrcpIF->set_volume(volume));
  }
  return false;
}

void AvrcpTGService::avrcpTgRcfeaturesCb(bt_bdaddr_t *bd_addr,
                                         btrc_remote_features_t features) {
  ADK_LOG_NOTICE(LOGTAG "%s: features %02x", __func__, features);
  struct CallbackData {
    btrc_remote_features_t features;
    bt_bdaddr_t bdAddr;
  };
  std::shared_ptr<CallbackData> data =
      std::make_shared<CallbackData>(CallbackData{features, *bd_addr});
  queueBtCallback([data](void) -> void {
      gAvrcpTGService->avrcpTgRcfeaturesHandler(data->bdAddr,data->features);
  });
}

void AvrcpTGService::avrcpTgGetplaystatusCb(bt_bdaddr_t *bd_addr) {
  ADK_LOG_INFO(LOGTAG "%s -- Unsupported", __func__);
}

void AvrcpTGService::avrcpTgListplayerappAttrCb(bt_bdaddr_t *bd_addr) {
  ADK_LOG_INFO(LOGTAG "%s -- Unsupported", __func__);
}

void AvrcpTGService::avrcpTgListplayerappValuesCb(btrc_player_attr_t attr_id,
                                                  bt_bdaddr_t *bd_addr) {
  ADK_LOG_INFO(LOGTAG "%s -- Unsupported", __func__);
}

void AvrcpTGService::avrcpTgGetplayerappValueCb(uint8_t num_attr,
                                                btrc_player_attr_t *p_attrs,
                                                bt_bdaddr_t *bd_addr) {
  ADK_LOG_INFO(LOGTAG "%s -- Unsupported", __func__);
}

void AvrcpTGService::avrcpTgSetplayerappValueCb(btrc_player_settings_t *p_vals,
                                                bt_bdaddr_t *bd_addr) {
  ADK_LOG_INFO(LOGTAG "%s -- Unsupported", __func__);
}

void AvrcpTGService::avrcpTgGetelemattrCb(uint8_t num_attr,
                                          btrc_media_attr_t *p_attrs,
                                          bt_bdaddr_t *bd_addr) {
  ADK_LOG_INFO(LOGTAG "%s -- Unsupported", __func__);
}

void AvrcpTGService::avrcpTgRegnotiCb(btrc_event_id_t event_id, uint32_t param,
                                      bt_bdaddr_t *bd_addr) {
  ADK_LOG_INFO(LOGTAG "%s -- Unsupported", __func__);
}

void AvrcpTGService::avrcpTgVolchangedCb(uint8_t volume, uint8_t ctype,
                                         bt_bdaddr_t *bd_addr) {
  ADK_LOG_NOTICE(LOGTAG "%s", __func__);
  struct CallbackData {
    bt_bdaddr_t bd_addr;
    uint8_t abs_vol;
    uint8_t ctype;
  };
  std::shared_ptr<CallbackData> data =
      std::make_shared<CallbackData>(CallbackData{*bd_addr, volume, ctype});
  queueBtCallback([data](void) -> void {
    const auto iter = gAvrcpTGService->m_AvrcpDevices.find(data->bd_addr);
    if (iter != gAvrcpTGService->m_AvrcpDevices.end()) {
      if((data->ctype == BTRC_RSP_ACCEPT)||(data->ctype == BTRC_RSP_REJ)) {
        iter->second->setAbsVolInprogress(false);
      }
      iter->second->setVolumeFromBt(data->abs_vol);
    }
  });
}

void AvrcpTGService::avrcpTgPassthroughCmdCb(int id, int keyState,
                                             bt_bdaddr_t *bdAddr) {
  ADK_LOG_NOTICE(LOGTAG "%s id = %d keyState = %d\n", __func__, id, keyState);
  struct CallbackData {
    int id;
    int keyState;
    bt_bdaddr_t bdAddr;
  };
  std::shared_ptr<CallbackData> data =
      std::make_shared<CallbackData>(CallbackData{id, keyState, *bdAddr});
  queueBtCallback([data](void) -> void {

    // TODO: need check on bdAddr ??
    int id = data->id;

    if ((id == CMD_ID_MUTED) && (data->keyState == KEY_RELEASED)) {
      const auto iter = gAvrcpTGService->m_AvrcpDevices.find(data->bdAddr);
      if (iter != gAvrcpTGService->m_AvrcpDevices.end()) {
        iter->second->setMutedFromBt();
      }
      return;
    }

    if ((id == CMD_ID_POWER) && (data->keyState == KEY_RELEASED)) {
      ADK_LOG_DEBUG(LOGTAG "CMD_ID_POWER\n");
      return;
    }

    // Send Command on Key released only
    if ((gAvrcpTGService->m_mprisPlayer) && (data->keyState == KEY_RELEASED)) {
      if (id == CMD_ID_VOL_UP) {
        ADK_LOG_DEBUG(LOGTAG "CMD_ID_VOL_UP\n");
      } else if (id == CMD_ID_VOL_DOWN) {
        ADK_LOG_DEBUG(LOGTAG "CMD_ID_VOL_DOWN\n");
      } else if (id == CMD_ID_PLAY) {
        ADK_LOG_DEBUG(LOGTAG "CMD_ID_PLAY\n");
        gAvrcpTGService->m_mprisPlayer->Resume();
        gAvrcpTGService->m_mprisPlayer->Play();
      } else if (id == CMD_ID_STOP) {
        ADK_LOG_DEBUG(LOGTAG "CMD_ID_STOP\n");
        gAvrcpTGService->m_mprisPlayer->Resume();
        gAvrcpTGService->m_mprisPlayer->Stop();
      } else if (id == CMD_ID_PAUSE) {
        gAvrcpTGService->m_mprisPlayer->Resume();
        gAvrcpTGService->m_mprisPlayer->Pause();
        ADK_LOG_DEBUG(LOGTAG "CMD_ID_PAUSE\n");
      } else if (id == CMD_ID_REWIND) {
        ADK_LOG_DEBUG(LOGTAG "CMD_ID_REWIND\n");
      } else if (id == CMD_ID_FF) {
        ADK_LOG_DEBUG(LOGTAG "CMD_ID_FF\n");
      } else if (id == CMD_ID_FORWARD) {
        ADK_LOG_DEBUG(LOGTAG "CMD_ID_FORWARD\n");
        gAvrcpTGService->m_mprisPlayer->Resume();
        gAvrcpTGService->m_mprisPlayer->Next();
      } else if (id == CMD_ID_BACKWARD) {
        ADK_LOG_DEBUG(LOGTAG "CMD_ID_BACKWARD\n");
        gAvrcpTGService->m_mprisPlayer->Resume();
        gAvrcpTGService->m_mprisPlayer->Previous();
      }
    }
    if ((gAvrcpTGService->m_mprisPlayer) && (data->keyState == KEY_PRESSED)) {
      if (id == CMD_ID_REWIND) {
        gAvrcpTGService->m_mprisPlayer->Rewind();
        ADK_LOG_DEBUG(LOGTAG "CMD_ID_REWIND\n");
      } else if (id == CMD_ID_FF) {
        gAvrcpTGService->m_mprisPlayer->Fastforward();
        ADK_LOG_DEBUG(LOGTAG "CMD_ID_FF\n");
      }
    }
  });
}

void AvrcpTGService::avrcpTgSetaddrplayerCmdCb(uint16_t player_id,
                                               bt_bdaddr_t *bd_addr) {
  ADK_LOG_INFO(LOGTAG "%s -- Unsupported", __func__);
}

void AvrcpTGService::avrcpTgSetbrowsedplayerCmdCb(uint16_t player_id,
                                                  bt_bdaddr_t *bd_addr) {
  ADK_LOG_INFO(LOGTAG "%s -- Unsupported", __func__);
}

void AvrcpTGService::avrcpTgGetfolderitemsCmdCb(
    uint8_t scope, uint32_t start_item, uint32_t end_item, uint8_t num_attr,
    uint32_t *p_attr_ids, uint16_t size, RawAddress *bd_addr) {
  ADK_LOG_NOTICE(LOGTAG "%s\n", __func__);
}

void AvrcpTGService::avrcpTgChangePathCb(uint8_t direction, uint8_t *folder_uid,
                                         RawAddress *bd_addr) {
  ADK_LOG_INFO(LOGTAG "%s -- Unsupported", __func__);
  ;
}

void AvrcpTGService::avrcpTgGetItemAttrCb(uint8_t scope, uint8_t *uid,
                                          uint16_t uid_counter,
                                          uint8_t num_attr,
                                          btrc_media_attr_t *p_attrs,
                                          RawAddress *bd_addr) {
  ADK_LOG_INFO(LOGTAG "%s -- Unsupported", __func__);
}

void AvrcpTGService::avrcpTgPlayItemCb(uint8_t scope, uint16_t uid_counter,
                                       uint8_t *uid, RawAddress *bd_addr) {
  ADK_LOG_INFO(LOGTAG "%s -- Unsupported", __func__);
}

void AvrcpTGService::avrcpTgAddToNowPlayingCb(uint8_t scope, uint8_t *uid,
                                              uint16_t uid_counter,
                                              RawAddress *bd_addr) {
  ADK_LOG_INFO(LOGTAG "%s -- Unsupported", __func__);
}

void AvrcpTGService::avrcpTgConnectionStateCb(bool state, bt_bdaddr_t *bdAddr) {
  ADK_LOG_NOTICE(LOGTAG "%s state %d\n", __func__, state);
  struct CallbackData {
    bool state;
    bt_bdaddr_t bdAddr;
  };
  std::shared_ptr<CallbackData> data =
      std::make_shared<CallbackData>(CallbackData{state, *bdAddr});
  queueBtCallback([data](void) -> void {
    if (data->state) {
      gAvrcpTGService->deviceConnectedHandler(data->bdAddr);
    } else {
      gAvrcpTGService->deviceDisconnectedHandler(data->bdAddr);
    }
  });
}

void AvrcpTGService::deviceConnectedHandler(const bt_bdaddr_t &bdAddr) {
  Device *pAvrcpDev = nullptr;
  ADK_LOG_NOTICE(LOGTAG " deviceConnectedHandler \n");
  if (m_AvrcpDevices.find(bdAddr) != m_AvrcpDevices.end()) {
    ADK_LOG_NOTICE(LOGTAG " Device Already Connected\n");
  } else {
    // Add the device object reference to avrcp connected device list
    pAvrcpDev = getAdapter()->getDevice(bdAddr);
    if (pAvrcpDev) {
      m_AvrcpDevices.insert({bdAddr, pAvrcpDev});
    }
  }
}

void AvrcpTGService::deviceDisconnectedHandler(const bt_bdaddr_t &bdAddr) {
  ADK_LOG_NOTICE(LOGTAG "%s\n", __func__);
  const auto &deviceIter = m_AvrcpDevices.find(bdAddr);
  if (deviceIter != m_AvrcpDevices.end()) {
    ADK_LOG_NOTICE(LOGTAG " Device is part of the connected list\n");
    Device *pAvrcpDev = deviceIter->second;
    pAvrcpDev->setAbsVolumeSupport(false);
    pAvrcpDev->setAbsVolInprogress(false);
    m_AvrcpDevices.erase(
        deviceIter);  // TODO: check that we are not leaking a Device
  }
}


void AvrcpTGService::avrcpTgRcfeaturesHandler(const bt_bdaddr_t &bdAddr,
                                              btrc_remote_features_t features) {
  const auto &deviceIter = m_AvrcpDevices.find(bdAddr);
  if (deviceIter != m_AvrcpDevices.end()) {
    Device *pAvrcpDev = deviceIter->second;
    if ((features & BTRC_FEAT_ABSOLUTE_VOLUME) != 0) {
      ADK_LOG_NOTICE(LOGTAG "%s, Abs vol supported for dev ");
      pAvrcpDev->setAbsVolumeSupport(true);
    } else {
      ADK_LOG_NOTICE(LOGTAG "%s, Abs vol NOT supported for dev ");
      pAvrcpDev->setAbsVolumeSupport(false);
    }
  }
  else{
      ADK_LOG_NOTICE(LOGTAG "%s, Device is not part of connected list ");
  }
}
