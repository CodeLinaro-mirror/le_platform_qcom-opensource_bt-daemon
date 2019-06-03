/*
 * Copyright (c) 2018, The Linux Foundation. All rights reserved.
 * Not a Contribution.
 * Copyright (C) 2013 The Android Open Source Project
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *      http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#ifndef GATT_NATIVE_INTERFACE_V2_HPP
#define GATT_NATIVE_INTERFACE_V2_HPP

#pragma once
#include "GattNativeDefines.hpp"
#include <hardware/bluetooth.h>
#include <hardware/bt_gatt.h>
#include <systemdq/sd-bus.h>

namespace gatt {

class GattNativeInterfaceV2a{
  private:
    const bt_interface_t * bluetooth_interface;
    sd_bus_slot *m_sdbusSlot;
  public:
    static btgatt_interface_t *sGattIf;
  public:
     GattNativeInterfaceV2a(const bt_interface_t *bt_interface);
    ~GattNativeInterfaceV2a();
    bool initSDBus();
    void deinitSDBus();

    static int sd_gattSample(sd_bus_message *m, void *userdata, sd_bus_error *ret_error);   // should be removed
    static int gattClientGetDeviceTypeNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error);
    static int gattClientRegisterAppNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error);
    static int gattClientUnregisterAppNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error);
    static int registerScannerNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error);
    static int unregisterScannerNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error);
    static int gattClientScanNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error);
    static int gattClientConnectNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error);
    static int gattClientDisconnectNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error);
    static int gattClientSetPreferredPhyNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error);
    static int gattClientReadPhyNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error);
    static int gattClientRefreshNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error);
    static int gattClientSearchServiceNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error);
    static int gattClientDiscoverServiceByUuidNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error);
    static int gattClientGetGattDbNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error);
    static int gattClientReadCharacteristicNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error);
    static int gattClientReadUsingCharacteristicUuidNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error);
    static int gattClientReadDescriptorNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error);
    static int gattClientWriteCharacteristicNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error);
    static int gattClientExecuteWriteNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error);
    static int gattClientWriteDescriptorNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error);
    static int gattClientRegisterForNotificationsNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error);
    static int gattClientReadRemoteRssiNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error);
    static int gattSetScanParametersNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error);
    static int getOwnAddressNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error);
    static int gattClientScanFilterParamAddNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error);
    static int gattClientScanFilterParamDeleteNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error);
    static int gattClientScanFilterParamClearAllNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error);
    static int gattClientScanFilterAddNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error);
    static int gattClientScanFilterClearNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error);
    static int gattClientScanFilterEnableNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error);
    static int gattClientConfigureMTUNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error);
    static int gattConnectionParameterUpdateNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error);
    static int gattClientConfigBatchScanStorageNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error);
    static int gattClientStartBatchScanNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error);
    static int gattClientStopBatchScanNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error);
    static int gattClientReadScanReportsNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error);

    static int gattServerRegisterAppNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error);
    static int gattServerUnregisterAppNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error);
    static int gattServerConnectNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error);
    static int gattServerDisconnectNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error);
    static int gattServerSetPreferredPhyNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error);
    static int gattServerReadPhyNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error);
    static int gattServerAddServiceNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error);
    static int gattServerStopServiceNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error);
    static int gattServerDeleteServiceNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error);
    static int gattServerSendIndicationNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error);
    static int gattServerSendNotificationNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error);
    static int gattServerSendResponseNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error);
    static int startAdvertisingSetNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error);
    static int stopAdvertisingSetNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error);
    static int enableAdvertisingSetNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error);
    static int setAdvertisingDataNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error);
    static int setScanResponseDataNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error);
    static int setAdvertisingParametersNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error);
    static int setPeriodicAdvertisingParametersNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error);
    static int setPeriodicAdvertisingDataNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error);
    static int setPeriodicAdvertisingEnableNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error);
    static int startSyncNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error);
    static int stopSyncNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error);
    static int gattTestNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error);
};
}  // namespace gatt

#endif
