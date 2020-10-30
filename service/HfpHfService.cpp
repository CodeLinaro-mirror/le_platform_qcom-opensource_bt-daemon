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

#include "HfpHfService.hpp"
#include "Adapter.hpp"
#include "VoiceCallManager.hpp"

#define LOGTAG "HFP_HF_SERVICE "

HfpHfService *HfpHfService::gHfpHfService = nullptr;

static constexpr uint8_t maxOfonoVolume = 100;
static constexpr  uint8_t maxFluorideVolume = 15;

HfpHfService::HfpHfService(Adapter *pAdapter, VoiceCallManager *pVCMgr) :
                              ProfileService(pAdapter, LOCAL_UUID, REMOTE_UUID),
                              m_hfpClientInterface(nullptr),
                              m_deviceState(kDisconnected),
                              m_phoneNumber(""),
                              m_voiceCallManager(pVCMgr),
                              m_speakerVolume(0),
                              m_micVolume(0),
                              m_muted(false) {
  gHfpHfService = this;
}

HfpHfService::~HfpHfService() {
  ADK_LOG_NOTICE(LOGTAG "%s\n", __func__);
  // Disable service in case it has not explicitly been done already
  disableService();
  gHfpHfService = nullptr;
}

static bthf_client_callbacks_t sBluetoothHfpClientCallbacks = {
    sizeof(sBluetoothHfpClientCallbacks),
    HfpHfService::connectionStateCb,
    HfpHfService::audioStateCb,
    nullptr, //vr_cmd_cb,
    nullptr, //network_state_cb,
    nullptr, //network_roaming_cb,
    nullptr, //network_signal_cb,
    nullptr, //battery_level_cb,
    nullptr, //current_operator_cb,
    HfpHfService::callCb,
    HfpHfService::callsetupCb,
    nullptr, //callheld_cb,
    nullptr, //resp_and_hold_cb,
    HfpHfService::clipCb,
    nullptr, //call_waiting_cb,
    nullptr, //current_calls_cb,
    HfpHfService::volumeChangeCb,
    HfpHfService::cmdCompleteCb,
    nullptr, //subscriber_info_cb,
    nullptr, //in_band_ring_cb,
    nullptr, //last_voice_tag_number_cb,
    HfpHfService::ringIndicationCb,
};

void HfpHfService::enableService() {
  ADK_LOG_NOTICE(LOGTAG "%s\n", __func__);

  const bt_interface_t *pBtIf = getAdapter()->getBtInterface();
  if (!pBtIf) {
    ADK_LOG_NOTICE(LOGTAG "enableService failed: no Bt interface\n");
    return;
  }

  m_hfpClientInterface = (bthf_client_interface_t*)pBtIf->get_profile_interface(
                                          BT_PROFILE_HANDSFREE_CLIENT_ID);
  if (!m_hfpClientInterface) {
    ADK_LOG_NOTICE(LOGTAG "enableService failed: no hfp interface\n");
    return;
  }

  bt_status_t status = m_hfpClientInterface->init(&sBluetoothHfpClientCallbacks);
  if (status != BT_STATUS_SUCCESS) {
    ADK_LOG_NOTICE(LOGTAG "enable service failed: Fluoride init failed");
  }

  serviceState() = State::kRunning;

  ADK_LOG_NOTICE(LOGTAG "enableService: running\n");
}

void HfpHfService::disableService() {
  ADK_LOG_NOTICE(LOGTAG "%s\n", __func__);

  if (m_hfpClientInterface) {
    m_hfpClientInterface->cleanup();
    m_hfpClientInterface = nullptr;
  }
  serviceState() = State::kStopped;
}

bool HfpHfService::connect(bt_bdaddr_t *devAddr) {
  ADK_LOG_NOTICE(LOGTAG "%s\n", __func__);
  if (getDeviceState() == DeviceState::kConnected ||
      getDeviceState() == DeviceState::kPending) {
    ADK_LOG_NOTICE(LOGTAG " HFP HF active connection with %s\n",
                   m_connectedDevAddr.ToString().c_str());
    return false;
  }

  if((m_hfpClientInterface) &&
      (m_hfpClientInterface->connect(devAddr) == BT_STATUS_SUCCESS)) {
      setDeviceForService(DeviceState::kPending, *devAddr);
    ADK_LOG_NOTICE(LOGTAG
                   "HFP HF connection initiated with device %s",
                   devAddr->ToString().c_str());
    return true;
  }

  return false;
}

bool HfpHfService::disconnect(bt_bdaddr_t *devAddr) {
  ADK_LOG_NOTICE(LOGTAG "%s\n", __func__);
  if (getDeviceState() == DeviceState::kDisconnected) {
    ADK_LOG_NOTICE(LOGTAG " No A2DP Sink Active connection available \n");
    return false;
  }
  if (m_connectedDevAddr == *devAddr) {
    ADK_LOG_NOTICE(LOGTAG " HFP HF Disconnecting from %s\n",
                   m_connectedDevAddr.ToString().c_str());
    if (m_hfpClientInterface) {
      m_hfpClientInterface->disconnect(devAddr);
      setDeviceForService(DeviceState::kPending, *devAddr);
      return true;
    }
  } else {
    ADK_LOG_NOTICE(LOGTAG "Invalid address %s. Connected address is %s\n",
                   devAddr->ToString().c_str(), m_connectedDevAddr.ToString().c_str());
  }
  return false;
}

Device* HfpHfService::getConnectedDevice() {
  ADK_LOG_NOTICE(LOGTAG "%s\n", __func__);
  if (getDeviceState() == DeviceState::kDisconnected) {
    return nullptr;
  }

  return getAdapter()->getDevice(m_connectedDevAddr);
}

bool HfpHfService::dial(const std::string &phoneNumber) {
  ADK_LOG_NOTICE(LOGTAG "%s phoneNumber: %s\n", __func__, phoneNumber.c_str());

  if (!m_hfpClientInterface) {
    ADK_LOG_ERROR("%s: No hfp client interface available.", __func__);
    return false;
  }

  if (m_deviceState != kConnected) {
    ADK_LOG_ERROR("%s: No connected remote device.", __func__);
    return false;
  }

  m_phoneNumber = phoneNumber;

  return (m_hfpClientInterface->dial(&m_connectedDevAddr, m_phoneNumber.c_str()) == BT_STATUS_SUCCESS);
}

bool HfpHfService::answer() {
  ADK_LOG_NOTICE(LOGTAG "%s\n", __func__);

  if (!m_hfpClientInterface) {
    ADK_LOG_ERROR("%s: No hfp client interface available.", __func__);
    return false;
  }

  if (m_deviceState != kConnected) {
    ADK_LOG_ERROR("%s: No connected remote device.", __func__);
    return false;
  }
  //todo: Add more checks
  return (m_hfpClientInterface->handle_call_action(&m_connectedDevAddr, BTHF_CLIENT_CALL_ACTION_ATA, 0) == BT_STATUS_SUCCESS);
}

bool HfpHfService::hangup() {
  ADK_LOG_NOTICE(LOGTAG "%s\n", __func__);

    if (!m_hfpClientInterface) {
    ADK_LOG_ERROR("%s: No hfp client interface available.", __func__);
    return false;
  }

  if (m_deviceState != kConnected) {
    ADK_LOG_ERROR("%s: No connected remote device.", __func__);
    return false;
  }
  //todo: add more checks
  return (m_hfpClientInterface->handle_call_action(&m_connectedDevAddr, BTHF_CLIENT_CALL_ACTION_CHUP, 0) == BT_STATUS_SUCCESS);
}

bool HfpHfService::setSpeakerVolume(uint8_t speakerVolume) {
  ADK_LOG_NOTICE(LOGTAG "%s volume: %d\n", __func__, speakerVolume);

    if (!m_hfpClientInterface) {
    ADK_LOG_ERROR("%s: No hfp client interface available.", __func__);
    return false;
  }

  if (m_deviceState != kConnected) {
    ADK_LOG_ERROR("%s: No connected remote device.", __func__);
    return false;
  }

  uint8_t mappedSpeakerVolume = ((static_cast<double>(speakerVolume)/maxOfonoVolume)) * maxFluorideVolume;

  if (!(m_hfpClientInterface->volume_control(&m_connectedDevAddr, BTHF_CLIENT_VOLUME_TYPE_SPK, mappedSpeakerVolume) == BT_STATUS_SUCCESS)) {
    ADK_LOG_ERROR(LOGTAG "Failed to set speaker volume in bt stack");
    return false;
  }

  m_speakerVolume = speakerVolume;
  return true;
}

bool HfpHfService::setMute(bool mute) {
  ADK_LOG_NOTICE(LOGTAG "%s mute: %d", __func__, mute);
  if (m_muted == mute) {
    return true;
  }

  if (mute) {
    if (m_hfpClientInterface->volume_control(&m_connectedDevAddr, BTHF_CLIENT_VOLUME_TYPE_MIC, 0)
            == BT_STATUS_SUCCESS) {
      return true;
    } else {
      ADK_LOG_ERROR(LOGTAG "Failed to set microphone volume");
      return false;
    }
  } else {
    if (m_hfpClientInterface->volume_control(&m_connectedDevAddr, BTHF_CLIENT_VOLUME_TYPE_MIC, m_micVolume)
            == BT_STATUS_SUCCESS) {
      return true;
    } else {
      ADK_LOG_ERROR(LOGTAG "Failed to set microphone volume");
      return false;
    }
  }
}

void HfpHfService::connectionStateCb(const bt_bdaddr_t* bd_addr, bthf_client_connection_state_t state,
                                unsigned int peer_feat, unsigned chld_feat) {
  ADK_LOG_NOTICE(LOGTAG "%s\n", __func__);

  struct CallbackData {
    bthf_client_connection_state_t state;
    bt_bdaddr_t bd_addr;
  };

  std::shared_ptr<CallbackData> data =
      std::make_shared<CallbackData>(CallbackData{state, *bd_addr});

  queueBtCallback([data](void) -> void {
    if (!gHfpHfService) {
      ADK_LOG_ERROR("connectionStateCb: No pointer to HFP HF service available.");
      return;
    }

    switch (data->state) {
      case BTHF_CLIENT_CONNECTION_STATE_DISCONNECTED: {
        ADK_LOG_NOTICE(LOGTAG "BTHF_CLIENT_CONNECTION_STATE_DISCONNECTED\n");
        Device *dev = gHfpHfService->getConnectedDevice();
        if (!dev) {
          ADK_LOG_ERROR(LOGTAG "No device available");
          return;
        }
        dev->devRemoveConnection(gHfpHfService->srvUUID(), gHfpHfService->remoteUUID());
        gHfpHfService->setDeviceForService(kDisconnected, {});
        break;
      }
      case BTHF_CLIENT_CONNECTION_STATE_CONNECTING:
        gHfpHfService->setDeviceForService(kPending, data->bd_addr);
        break;
      case BTHF_CLIENT_CONNECTION_STATE_CONNECTED: {
        ADK_LOG_NOTICE(LOGTAG "BTHF_CLIENT_CONNECTION_STATE_CONNECTED\n");
        gHfpHfService->setDeviceForService(kConnected, data->bd_addr);
        Device *dev = gHfpHfService->getConnectedDevice();
        if (!dev) {
          ADK_LOG_ERROR(LOGTAG "No device available");
          return;
        }
        dev->devAddConnection(gHfpHfService->srvUUID());
        break;
      }
      case BTHF_CLIENT_CONNECTION_STATE_SLC_CONNECTED:
        ADK_LOG_NOTICE(LOGTAG "BTHF_CLIENT_CONNECTION_STATE_SLC_CONNECTED\n");
        break;
      case BTHF_CLIENT_CONNECTION_STATE_DISCONNECTING:
        ADK_LOG_NOTICE(LOGTAG "BTHF_CLIENT_CONNECTION_STATE_DISCONNECTING\n");
        gHfpHfService->setDeviceForService(kPending, data->bd_addr);
        break;
      default:
        ADK_LOG_ERROR(LOGTAG "connectionStateCb: Invalid state for connection");
    }
  });
}

void HfpHfService::audioStateCb(const bt_bdaddr_t* bd_addr, bthf_client_audio_state_t state) {
  ADK_LOG_NOTICE(LOGTAG "Received Audio State Callback %d from %s\n", state, bd_addr->ToString().c_str());
  if (gHfpHfService == nullptr || gHfpHfService->m_voiceCallManager == nullptr) {
    ADK_LOG_WARNING(LOGTAG "Services not ready");
    return;
  }
  if (gHfpHfService->m_connectedDevAddr != *bd_addr) {
    ADK_LOG_WARNING(LOGTAG "Remote device addr received different to connected device address: %s",
                      gHfpHfService->m_connectedDevAddr.ToString().c_str());
    return;
  }

  struct CallbackData {
    bthf_client_audio_state_t state;
    bt_bdaddr_t bd_addr;
  };

  std::shared_ptr<CallbackData> data =
      std::make_shared<CallbackData>(CallbackData{state, *bd_addr});

  queueBtCallback([data](void) -> void {
    if (gHfpHfService == nullptr || gHfpHfService->m_voiceCallManager == nullptr) {
      ADK_LOG_WARNING(LOGTAG "Services not ready");
      return;
    }
    Device *device = gHfpHfService->getAdapter()->getDevice(data->bd_addr);
    if (device == nullptr) {
      return;
    }
    bool audioWbs = false;
    switch (data->state) {
      case BTHF_CLIENT_AUDIO_STATE_DISCONNECTED:
        ADK_LOG_DEBUG(LOGTAG "BTHF_CLIENT_AUDIO_STATE_DISCONNECTED");
        if (gHfpHfService->m_voiceCallManager->getVoiceCall(data->bd_addr) == nullptr) {
          ADK_LOG_ERROR(LOGTAG "No Voicecall object");
          return;
        }
        if (!gHfpHfService->m_voiceCallManager->getVoiceCall(data->bd_addr)->requestDisconnection()) {
          ADK_LOG_ERROR(LOGTAG "requestDisconnection failed");
        }
        break;
      case BTHF_CLIENT_AUDIO_STATE_CONNECTING:
        ADK_LOG_DEBUG(LOGTAG "BTHF_CLIENT_AUDIO_STATE_CONNECTING");
        break;
      case BTHF_CLIENT_AUDIO_STATE_CONNECTED_MSBC:
        ADK_LOG_DEBUG(LOGTAG "BTHF_CLIENT_AUDIO_STATE_CONNECTED_MSBC");
        audioWbs = true;
        // intentional fall through.
      case BTHF_CLIENT_AUDIO_STATE_CONNECTED:
        ADK_LOG_DEBUG(LOGTAG "BTHF_CLIENT_AUDIO_STATE_CONNECTED");
        if (!gHfpHfService->m_voiceCallManager->getVoiceCall(data->bd_addr)->triggerNewConnection(audioWbs)) {
          ADK_LOG_ERROR(LOGTAG "triggerNewConnection failed");
        }
        break;
      default:
        ADK_LOG_ERROR(LOGTAG "State unexpected");
        break;
    }
  });
}

void HfpHfService::clipCb(const bt_bdaddr_t* bd_addr, const char *number) {
  ADK_LOG_NOTICE(LOGTAG "%s number %s \n", __func__, number);

  if (gHfpHfService->m_connectedDevAddr != *bd_addr) {
    ADK_LOG_WARNING(LOGTAG "Remote device addr received different to connected device address: %s",
                      gHfpHfService->m_connectedDevAddr.ToString().c_str());
    return;
  }

  struct CallbackData {
    bt_bdaddr_t bd_addr;
    std::string lineNumber;
  };

  std::shared_ptr<CallbackData> data =
      std::make_shared<CallbackData>(CallbackData{*bd_addr, number});

  queueBtCallback([data](void) -> void {
    if (!gHfpHfService) {
      ADK_LOG_ERROR("clipCb: No pointer to HFP HF service available.");
      return;
    }
    gHfpHfService->m_voiceCallManager->getVoiceCall(data->bd_addr)->setLineId(data->lineNumber);
  });
}

void HfpHfService::callCb(const bt_bdaddr_t* bd_addr, bthf_client_call_t state) {
  ADK_LOG_NOTICE(LOGTAG "%s\n", __func__);

  if (gHfpHfService->m_connectedDevAddr != *bd_addr) {
    ADK_LOG_WARNING(LOGTAG "Remote device addr received different to connected device address: %s",
                      gHfpHfService->m_connectedDevAddr.ToString().c_str());
    return;
  }

  struct CallbackData {
    bthf_client_call_t state;
    bt_bdaddr_t bd_addr;
  };

  std::shared_ptr<CallbackData> data =
      std::make_shared<CallbackData>(CallbackData{state, *bd_addr});

  queueBtCallback([data](void) -> void {
    if (!gHfpHfService) {
      ADK_LOG_ERROR("callCb: No pointer to HFP HF service available.");
      return;
    }

    switch(data->state) {
      case BTHF_CLIENT_CALL_NO_CALLS_IN_PROGRESS:
        ADK_LOG_NOTICE(LOGTAG "callCb: BTHF_CLIENT_CALL_NO_CALLS_IN_PROGRESS");
        if (gHfpHfService->m_voiceCallManager->getVoiceCall(data->bd_addr)) {
          gHfpHfService->m_voiceCallManager->getVoiceCall(data->bd_addr)->setState(VoiceCall::kDisconnected);
          gHfpHfService->m_voiceCallManager->stopVoiceCall(data->bd_addr);
        }
        break;
      case BTHF_CLIENT_CALL_CALLS_IN_PROGRESS:
        ADK_LOG_NOTICE(LOGTAG "callCb: BTHF_CLIENT_CALL_CALLS_IN_PROGRESS");
        gHfpHfService->m_voiceCallManager->getVoiceCall(data->bd_addr)->setState(VoiceCall::kActive);
        break;
      default:
        ADK_LOG_ERROR(LOGTAG "callCb: Invalid call state.");
        break;
    }
  });
}

void HfpHfService::callsetupCb(const bt_bdaddr_t* bd_addr, bthf_client_callsetup_t state) {
  ADK_LOG_NOTICE(LOGTAG "%s state %d\n", __func__, state);

  if (gHfpHfService->m_connectedDevAddr != *bd_addr) {
    ADK_LOG_WARNING(LOGTAG "Remote device addr received different to connected device address: %s",
                      gHfpHfService->m_connectedDevAddr.ToString().c_str());
    return;
  }

  struct CallbackData {
    bthf_client_callsetup_t state;
    bt_bdaddr_t bd_addr;
  };

  std::shared_ptr<CallbackData> data =
      std::make_shared<CallbackData>(CallbackData{state, *bd_addr});

  queueBtCallback([data](void) -> void {
    if (!gHfpHfService) {
      ADK_LOG_ERROR("callsetupCb: No pointer to HFP HF service available.");
      return;
    }

    Device *dev = gHfpHfService->getConnectedDevice();

    switch (data->state) {
      case BTHF_CLIENT_CALLSETUP_OUTGOING:
        ADK_LOG_NOTICE(LOGTAG "callsetupCb: Outgoing call being setup");
        if (gHfpHfService->getDeviceState() != kConnected) {
          ADK_LOG_ERROR(LOGTAG "No remote device connected");
          return;
        }
        if (gHfpHfService->m_voiceCallManager->getVoiceCall(data->bd_addr) != nullptr) {
          ADK_LOG_ERROR(LOGTAG "callsetupCb: Voice call in progress");
          return;
        }
        if (nullptr == dev) {
          ADK_LOG_ERROR(LOGTAG "callsetupCb: No device available");
          return;
        }

        gHfpHfService->m_voiceCallManager->startVoiceCall(data->bd_addr, dev->getDeviceObjectPath());
        gHfpHfService->m_voiceCallManager->getVoiceCall(data->bd_addr)->setState(VoiceCall::kDialling);
        break;
      case BTHF_CLIENT_CALLSETUP_INCOMING:
        ADK_LOG_NOTICE(LOGTAG "callsetupCb: Incoming call being setup");
        if (nullptr == dev) {
          ADK_LOG_ERROR(LOGTAG "callsetupCb: No device available");
          return;
        }

        if (gHfpHfService->m_voiceCallManager->getVoiceCall(data->bd_addr) == nullptr) {
          gHfpHfService->m_voiceCallManager->startVoiceCall(data->bd_addr, dev->getDeviceObjectPath());
        }

        gHfpHfService->m_voiceCallManager->getVoiceCall(data->bd_addr)->setState(VoiceCall::kIncoming);
        break;
      case BTHF_CLIENT_CALLSETUP_ALERTING:
        ADK_LOG_NOTICE(LOGTAG "callsetupCb: Outgoing call now alerting");
        if (gHfpHfService->m_voiceCallManager->getVoiceCall(data->bd_addr) == nullptr) {
          ADK_LOG_ERROR(LOGTAG "callsetupCb: No Voicecall object");
          return;
        }
        gHfpHfService->m_voiceCallManager->getVoiceCall(data->bd_addr)->setState(VoiceCall::kAlerting);
        break;
      case BTHF_CLIENT_CALLSETUP_NONE:
        ADK_LOG_NOTICE(LOGTAG "callsetupCb: No Voicecall being setup");
        if (gHfpHfService->m_voiceCallManager->getVoiceCall(data->bd_addr) == nullptr) {
          ADK_LOG_ERROR(LOGTAG "callsetupCb: No Voicecall object");
          return;
        }
        gHfpHfService->m_voiceCallManager->getVoiceCall(data->bd_addr)->setRingTone("OFF");
        break;
      default:
        ADK_LOG_ERROR(LOGTAG "callsetupCb received an invalid state");
    }
  });
}

void HfpHfService::volumeChangeCb(const bt_bdaddr_t* bd_addr, bthf_client_volume_type_t type, int volume) {
  ADK_LOG_NOTICE(LOGTAG "%s type: %d volume: %d\n", __func__, type, volume);

  if (gHfpHfService->m_connectedDevAddr != *bd_addr) {
    ADK_LOG_WARNING(LOGTAG "Remote device addr received different to connected device address: %s",
                      gHfpHfService->m_connectedDevAddr.ToString().c_str());
    return;
  }

  if (type == BTHF_CLIENT_VOLUME_TYPE_MIC) {
    gHfpHfService->m_micVolume = volume;
    //gHfpHfService->m_voiceCallManager->getVoiceCall(data->bd_addr)->update
  } else if (type == BTHF_CLIENT_VOLUME_TYPE_SPK){
    // Convert from 0-15 to 0-100 Ofono range
    gHfpHfService->m_speakerVolume = (volume * maxOfonoVolume) / maxFluorideVolume;
    gHfpHfService->m_voiceCallManager->getVoiceCall(*bd_addr)->updateSpeakerVolume();
  } else {
    ADK_LOG_ERROR(LOGTAG "volumeChangeCb invalid volume type");
  }
}

void HfpHfService::cmdCompleteCb(const bt_bdaddr_t* bd_addr, bthf_client_cmd_complete_t type, int cme) {
  ADK_LOG_NOTICE("%s", __func__);
}

void HfpHfService::ringIndicationCb(const bt_bdaddr_t* bd_addr) {
  ADK_LOG_NOTICE("%s", __func__);

  if (gHfpHfService->m_connectedDevAddr != *bd_addr) {
    ADK_LOG_WARNING(LOGTAG "Remote device addr received different to connected device address: %s",
                      gHfpHfService->m_connectedDevAddr.ToString().c_str());
    return;
  }

  struct CallbackData {
    bt_bdaddr_t bd_addr;
  };

  std::shared_ptr<CallbackData> data =
      std::make_shared<CallbackData>(CallbackData{*bd_addr});

  queueBtCallback([data](void) -> void {
    if (!gHfpHfService) {
      ADK_LOG_ERROR("ringIndicationCb: No pointer to HFP HF service available.");
      return;
    }
    gHfpHfService->m_voiceCallManager->getVoiceCall(data->bd_addr)->setRingTone("ON");
  });
}
