
#include <signal.h>
#include <string.h>

#include <hardware/bluetooth.h>
#include <hardware/hardware.h>

#include "hfpag_interface_a.hpp"
#include "GattNativeInterfaceV2_a.hpp"

#if defined(ALOGE)        // log output path : adb logcat
#define GATT_LOGE ALOGE
#define GATT_LOGW ALOGW
#define GATT_LOGI ALOGI
#define GATT_LOGD ALOGD
#else                     // log output path : stdout or jounald
#define GATT_LOGE ADK_LOG_ERROR
#define GATT_LOGW ADK_LOG_WARNING
#define GATT_LOGI ADK_LOG_INFO
#define GATT_LOGD ADK_LOG_DEBUG
#endif

#define LOG_TAG "btdaemon"         	// Logcat TAG
#define LOGTAG "Daemon-IPC"			// Log prefix

class IpcsHalMain {

	BleAdvertiserInterface *m_advertiser;

public:
	IpcsHalMain(const bt_interface_t *bt_interface);

    //
	// BT Interface Callback Functions
	// some of those will be a call to ipc client
	// 
	static void adapterStateChangeCb(bt_state_t state);
	static void adapterPropertiesCb(bt_status_t status, int numProperties,
									bt_property_t *properties);
	static void remoteDevicePropertiesCb(bt_status_t status, bt_bdaddr_t *bdAddr,
										 int numProperties,
										 bt_property_t *properties);
	static void deviceFoundCb(int numProperties, bt_property_t *properties);
	static void bondStateChangedCb(bt_status_t status, bt_bdaddr_t *bdAddr,
								   bt_bond_state_t state);
	static void aclStateChangedCb(bt_status_t status, bt_bdaddr_t *bdAddr,
								  bt_acl_state_t state);
	static void discoveryStateChangedCb(bt_discovery_state_t state);
	static void pinRequestCb(bt_bdaddr_t *bdAddr, bt_bdname_t *bdName,
							 uint32_t cod, bool min16Digit);
	static void sspRequestCb(bt_bdaddr_t *bdAddr, bt_bdname_t *bdName,
							 uint32_t cod, bt_ssp_variant_t pairingVariant,
							 uint32_t passKey);
	static void threadEventCb(bt_cb_thread_evt event);
	static void dutModeRecvCb(uint16_t opcode, uint8_t *buf, uint8_t len);
	static void leTestModeRecvCb(bt_status_t status, uint16_t pktCount);
	static void energyInfoCb(bt_activity_energy_info *energy_info,
							 bt_uid_traffic_t *uid_data);
};

static bt_callbacks_t *sBluetoothCallbacks_Parent = NULL;
static bt_callbacks_t sBluetoothCallbacks_hooks = {
    sizeof(sBluetoothCallbacks_hooks),  
	IpcsHalMain::adapterStateChangeCb,
    IpcsHalMain::adapterPropertiesCb, 
    IpcsHalMain::remoteDevicePropertiesCb,
    IpcsHalMain::deviceFoundCb,       
    IpcsHalMain::discoveryStateChangedCb,
    IpcsHalMain::pinRequestCb,        
    IpcsHalMain::sspRequestCb,	
    IpcsHalMain::bondStateChangedCb,  
    IpcsHalMain::aclStateChangedCb,
    IpcsHalMain::threadEventCb,       
    IpcsHalMain::dutModeRecvCb,
    IpcsHalMain::leTestModeRecvCb,    
    IpcsHalMain::energyInfoCb
};

typedef struct {
  size_t size;
  adapter_state_changed_callback adapter_state_changed_cb;
  adapter_properties_callback adapter_properties_cb;
  remote_device_properties_callback remote_device_properties_cb;
  device_found_callback device_found_cb;
  discovery_state_changed_callback discovery_state_changed_cb;
  pin_request_callback pin_request_cb;
  ssp_request_callback ssp_request_cb;
  bond_state_changed_callback bond_state_changed_cb;
  acl_state_changed_callback acl_state_changed_cb;
  callback_thread_event thread_evt_cb;
  dut_mode_recv_callback dut_mode_recv_cb;
  le_test_mode_callback le_test_mode_cb;
  energy_info_callback energy_info_cb;
} bt_callbacks_t_temp;

IpcsHalMain::IpcsHalMain(const bt_interface_t *bt_interface)
{

}

// BT Interface Callback Functions
void IpcsHalMain::adapterStateChangeCb(bt_state_t state)
{
	if (sBluetoothCallbacks_Parent)
		sBluetoothCallbacks_Parent->adapter_state_changed_cb(state);
	// do nothing, now
    GATT_LOGD(LOGTAG " (%s) state = %d, ", __FUNCTION__, state);
}
void IpcsHalMain::adapterPropertiesCb(bt_status_t status, int numProperties,
								bt_property_t *properties)
{
	if (sBluetoothCallbacks_Parent)
		sBluetoothCallbacks_Parent->adapter_properties_cb(status, numProperties, properties);
	// do nothing, now
    GATT_LOGD(LOGTAG " (%s) ", __FUNCTION__);

}
void IpcsHalMain::remoteDevicePropertiesCb(bt_status_t status, bt_bdaddr_t *bdAddr,
									 int numProperties,
									 bt_property_t *properties)
{
	if (sBluetoothCallbacks_Parent)
		sBluetoothCallbacks_Parent->remote_device_properties_cb(status, bdAddr, numProperties, properties);
	// do nothing, now
    GATT_LOGD(LOGTAG " (%s) ", __FUNCTION__);
}
void IpcsHalMain::deviceFoundCb(int numProperties, bt_property_t *properties)
{
	if (sBluetoothCallbacks_Parent)
		sBluetoothCallbacks_Parent->device_found_cb(numProperties, properties);
	// do nothing, now
    GATT_LOGD(LOGTAG " (%s) ", __FUNCTION__);
}
void IpcsHalMain::bondStateChangedCb(bt_status_t status, bt_bdaddr_t *bdAddr,
							   bt_bond_state_t state)
{
	if (sBluetoothCallbacks_Parent)
		sBluetoothCallbacks_Parent->bond_state_changed_cb(status, bdAddr, state);
	// do nothing, now
    GATT_LOGD(LOGTAG " (%s) ", __FUNCTION__);
}
void IpcsHalMain::aclStateChangedCb(bt_status_t status, bt_bdaddr_t *bdAddr,
							  bt_acl_state_t state)
{
	if (sBluetoothCallbacks_Parent)
		sBluetoothCallbacks_Parent->acl_state_changed_cb(status, bdAddr, state);
	// do nothing, now
    GATT_LOGD(LOGTAG " (%s) ", __FUNCTION__);
}
void IpcsHalMain::discoveryStateChangedCb(bt_discovery_state_t state)
{
	if (sBluetoothCallbacks_Parent)
		sBluetoothCallbacks_Parent->discovery_state_changed_cb(state);
	// do nothing, now
    GATT_LOGD(LOGTAG " (%s) ", __FUNCTION__);
}
void IpcsHalMain::pinRequestCb(bt_bdaddr_t *bdAddr, bt_bdname_t *bdName,
						 uint32_t cod, bool min16Digit)
{
	if (sBluetoothCallbacks_Parent)
		sBluetoothCallbacks_Parent->pin_request_cb(bdAddr, bdName, cod, min16Digit);

	// do nothing, now
    GATT_LOGD(LOGTAG " (%s) ", __FUNCTION__);
}
void IpcsHalMain::sspRequestCb(bt_bdaddr_t *bdAddr, bt_bdname_t *bdName,
						 uint32_t cod, bt_ssp_variant_t pairingVariant,
						 uint32_t passKey)
{
	if (sBluetoothCallbacks_Parent)
		sBluetoothCallbacks_Parent->ssp_request_cb(bdAddr, bdName, cod, pairingVariant, passKey);

	// do nothing, now
    GATT_LOGD(LOGTAG " (%s) ", __FUNCTION__);
}
void IpcsHalMain::threadEventCb(bt_cb_thread_evt event)
{
	if (sBluetoothCallbacks_Parent)
		sBluetoothCallbacks_Parent->thread_evt_cb(event);
	// do nothing, now
    GATT_LOGD(LOGTAG " (%s) ", __FUNCTION__);
}
void IpcsHalMain::dutModeRecvCb(uint16_t opcode, uint8_t *buf, uint8_t len)
{
	if (sBluetoothCallbacks_Parent)
		sBluetoothCallbacks_Parent->dut_mode_recv_cb(opcode, buf, len);
	// do nothing, now

    GATT_LOGD(LOGTAG " (%s) ", __FUNCTION__);
}
void IpcsHalMain::leTestModeRecvCb(bt_status_t status, uint16_t pktCount)
{
	if (sBluetoothCallbacks_Parent)
		sBluetoothCallbacks_Parent->le_test_mode_cb(status, pktCount);
	// do nothing, now
    GATT_LOGD(LOGTAG " (%s) ", __FUNCTION__);

}
void IpcsHalMain::energyInfoCb(bt_activity_energy_info *energy_info,
						 bt_uid_traffic_t *uid_data)
{
	if (sBluetoothCallbacks_Parent)
		sBluetoothCallbacks_Parent->energy_info_cb(energy_info, uid_data);
	// do nothing, now
    GATT_LOGD(LOGTAG " (%s) ", __FUNCTION__);
}

IpcsHalMain *_IpcsHalMain = NULL;
gatt::GattNativeInterfaceV2a *_GattNative = NULL;

void ipcs_hal_init(const bt_interface_t *bt_interface)
{
    GATT_LOGD(LOGTAG " (%s) begin", __FUNCTION__);

	if (_IpcsHalMain == NULL){
		_IpcsHalMain = new IpcsHalMain(bt_interface);
		GATT_LOGD(LOGTAG " (%s) IpcsHalMain is created", __FUNCTION__);
	}
	if (_GattNative == NULL){
		_GattNative = new gatt::GattNativeInterfaceV2a(bt_interface);
		GATT_LOGD(LOGTAG " (%s) GattNativeInterfaceV2a is created ", __FUNCTION__);
	}

	int res;
	res = hfpag_interface_a_init(bt_interface);
	if (res != 0){
		GATT_LOGE(LOGTAG, "(%s) fail to init hfpag_interface_a", __FUNCTION__);
	}
    GATT_LOGD(LOGTAG " (%s) endi", __FUNCTION__);
}

void ipcs_hal_deinit(void)
{
    GATT_LOGD(LOGTAG " (%s) ", __FUNCTION__);
	hfpag_interface_a_deinit();
	sBluetoothCallbacks_Parent = NULL;
}

bt_callbacks_t *ipcs_hal_hooks (bt_callbacks_t *sBluetoothCallbacks_a)
{
	sBluetoothCallbacks_Parent = sBluetoothCallbacks_a;
	return &sBluetoothCallbacks_hooks;
}

