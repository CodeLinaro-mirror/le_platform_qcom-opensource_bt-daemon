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

#include "HidService.hpp"
#include <iomanip>
#include <sstream>
#include <string>
#include "Adapter.hpp"
#include "Common.hpp"
#include "MediaManager.hpp"

#define LOGTAG "HID_SERVICE "

HidService *HidService::gHidService = nullptr;

void HidService::connection_state_cb(bt_bdaddr_t *bd_addr, bthh_connection_state_t state) {
  ADK_LOG_NOTICE(LOGTAG "Received Connection State Callback %d\n", state);
  bool device_connected = false;
  switch (state) {
    case BTHH_CONN_STATE_CONNECTED: {
      gHidService->setDeviceForService(DeviceState::kConnected, *bd_addr);
      device_connected = true;
    } break;
    case BTHH_CONN_STATE_CONNECTING: {
      gHidService->setDeviceForService(DeviceState::kPending, *bd_addr);
    } break;
    case BTHH_CONN_STATE_DISCONNECTING: {
      gHidService->setDeviceForService(DeviceState::kPending, *bd_addr);
    } break;
    case BTHH_CONN_STATE_DISCONNECTED: {
      gHidService->setDeviceForService(DeviceState::kDisconnected, *bd_addr);
    } break;
    case BTHH_CONN_STATE_FAILED_MOUSE_FROM_HOST:
    case BTHH_CONN_STATE_FAILED_KBD_FROM_HOST:
    case BTHH_CONN_STATE_FAILED_TOO_MANY_DEVICES:
    case BTHH_CONN_STATE_FAILED_NO_BTHID_DRIVER:
    case BTHH_CONN_STATE_FAILED_GENERIC:
    case BTHH_CONN_STATE_UNKNOWN:
      ADK_LOG_NOTICE(LOGTAG "Unknown State of Hid Connection");
      break;
    default:
      break;
  }
  if (gHidService->m_hidApp == nullptr) {
    ADK_LOG_WARNING(LOGTAG "No Hid App Registered. Can't update property");
    return;
  }
  if (!gHidService->m_hidApp->setDeviceConnected(device_connected)) {
    ADK_LOG_ERROR(LOGTAG "setDeviceConnected failed");
    return;
  }
}

void HidService::handshake_cb(bt_bdaddr_t *bd_addr, bthh_status_t hh_status) {
  ADK_LOG_NOTICE(LOGTAG "%s\n", __func__);
}

static bthh_callbacks_t sBluetoothHidCallbacks = {
    sizeof(sBluetoothHidCallbacks),
    HidService::connection_state_cb,
    NULL,
    NULL,
    NULL,
    NULL,
    NULL,
    HidService::handshake_cb,
};

void HidService::raw_hid_data_cb(uint8_t *rpt, uint16_t len, bool report_id_flag) {
  ADK_LOG_NOTICE(LOGTAG "%s\n", __func__);
  std::string data_hex_string;
  std::stringstream data_hex_string_stream;
  for (uint16_t i = 0; i < len; i++) {
    data_hex_string_stream << std::hex << std::setw(2) << std::setfill('0') << int(rpt[i]) << " ";
  }
  ADK_LOG_NOTICE(LOGTAG "device_address: %s, report_id_flag:%d, data_len:%d, raw_hid_data:%s\n", gHidService->getConnectedDevice().ToString().c_str(), report_id_flag, len, data_hex_string_stream.str().c_str());

  if (gHidService == nullptr) {
    return;
  }
  if (gHidService->m_hidApp != nullptr) {
    gHidService->m_hidApp->SendReport(rpt, len, report_id_flag);
  } else {
    ADK_LOG_WARNING(LOGTAG "No Hid App Registered. Can't Send Report");
  }
}

static bthh_vendor_callbacks_t sBtHhVendorCallbacks = {
    sizeof(sBtHhVendorCallbacks),
    HidService::raw_hid_data_cb,
};

HidService::HidService(Adapter *pAdapter)
    : ProfileService(pAdapter, LOCAL_UUID, REMOTE_UUID) {
  ADK_LOG_NOTICE(LOGTAG "%s\n", __func__);
  m_deviceState = DeviceState::kDisconnected;
}

HidService::~HidService() {
  ADK_LOG_NOTICE(LOGTAG "%s\n", __func__);
}

void HidService::enableService() {
  ADK_LOG_NOTICE(LOGTAG "%s\n", __func__);
  const bt_interface_t *pBtIf = getAdapter()->getBtInterface();
  if (!pBtIf) {
    ADK_LOG_NOTICE(LOGTAG "enableService failed: no Bt interface\n");
    return;
  }
  m_btHidIF = (bthh_interface_t *)pBtIf->get_profile_interface(BT_PROFILE_HIDHOST_ID);
  m_btHidVendorIF = (bthh_vendor_interface_t *)pBtIf->get_profile_interface(BT_PROFILE_HID_VENDOR_ID);

  if (!m_btHidIF || !m_btHidVendorIF) {
    ADK_LOG_NOTICE(LOGTAG "enableService failed: HID\n");
    return;
  }

  bt_status_t status = m_btHidIF->init(&sBluetoothHidCallbacks);
  if (status != BT_STATUS_SUCCESS) {
    ADK_LOG_NOTICE(LOGTAG "failed to init HID: %d\n", status);
  }

  status = m_btHidVendorIF->init_vendor(&sBtHhVendorCallbacks);
  if (status != BT_STATUS_SUCCESS) {
    ADK_LOG_NOTICE(LOGTAG "failed to init HID vendor: %d\n", status);
  }

  serviceState() = State::kRunning;

  // Reference for callback handling
  gHidService = this;
  ADK_LOG_NOTICE(LOGTAG "enableService: running\n");
}

void HidService::disableService() {
  ADK_LOG_NOTICE(LOGTAG "%s\n", __func__);
  // Clear any object associated with the base service like
  // endpoint connections and transport (if any).
  Device *device = getAdapter()->getDevice(m_connectedDevAddr);
  if (device) {
    device->devRemoveConnection(srvUUID());
  }
  serviceState() = State::kStopped;
  m_deviceState = DeviceState::kDisconnected;
  m_connectedDevAddr = {};
  gHidService = nullptr;
}

bool HidService::connect(bt_bdaddr_t *devAddr) {
  ADK_LOG_NOTICE(LOGTAG "%s\n", __func__);
  // Send the connection request for the device and update the device connection
  // state to pending
  if ((m_btHidIF) && (m_btHidIF->connect(devAddr) == BT_STATUS_SUCCESS)) {
    ADK_LOG_NOTICE(LOGTAG
        " HID connection initiated with device with %s\n",
        devAddr->ToString().c_str());
    setDeviceForService(DeviceState::kPending, *devAddr);
    return true;
  }
  return false;
}

bool HidService::disconnect(bt_bdaddr_t *devAddr) {
  ADK_LOG_NOTICE(LOGTAG "%s\n", __func__);
  if (getDeviceState() == DeviceState::kDisconnected) {
    ADK_LOG_NOTICE(LOGTAG " No HID Active connection available \n");
    return false;
  }
  if (getConnectedDevice() == *devAddr) {
    ADK_LOG_NOTICE(LOGTAG " HID Disconnecting from %s\n",
        getConnectedDevice().ToString().c_str());
    if (m_btHidIF) {
      m_btHidIF->disconnect(devAddr);
      setDeviceForService(DeviceState::kPending, *devAddr);
      return true;
    }
  }
  return false;
}
