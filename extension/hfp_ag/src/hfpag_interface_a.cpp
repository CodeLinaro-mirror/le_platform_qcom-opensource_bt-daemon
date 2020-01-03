/*
 Copyright (c) 2019, The Linux Foundation. All rights reserved.
 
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

#include <map>
#include <string>
#include <vector>
#include <array>
#include <memory>
#include <poll.h>
#include <iostream>
#include <fstream>
#include <stdio.h>
#include <pthread.h>
#include <systemdq/sd-bus.h>
#include <sys/eventfd.h>
#include <hardware/bluetooth.h>
#include <hardware/hardware.h>
#include <hardware/bt_hf.h>
#include "hardware/bt_hf_vendor.h"
#include "utils/Log.h"

#include "hfpag_interface_a.hpp"

using std::string;

#define LOG_TAG "btdaemon"
#define LOGTAG "hfpag_a" // Log prefix

#define DBUS_B_SVC_NAME   "com.qualcomm.qti.adk.btipc.app"
#define DBUS_B_IF_NAME    "com.qualcomm.qti.adk.btipc.app.hfpag"
#define DBUS_B_OBJ_PATH   "/com/qualcomm/qti/adk/btipc/app/hfpag"

#define DBUS_A_SVC_NAME   "com.qualcomm.qti.adk.btipc.daemon"
#define DBUS_A_IF_NAME    "com.qualcomm.qti.adk.btipc.daemon.hfpag"
#define DBUS_A_OBJ_PATH   "/com/qualcomm/qti/adk/btipc/daemon/hfpag"
#define DBUS_A_SVC_NAME_SENDER   "com.qualcomm.qti.adk.btipc.daemon.hfpag.sender"

#define CHECK_DBUS_CALL_RESULT(rtn, m)  {                                                     \
  ALOGD(LOGTAG "::%s call finished!!", __func__);                                             \
  if( rtn < 0 ) {                                                                             \
    ALOGE(LOGTAG "::%s Failed to call method : %d - %s", __func__, -rtn, strerror(-rtn));     \
  }                                                                                           \
  if( m != NULL ) sd_bus_message_unref(m);                                                  \
}

/* hfp ag interfaces via dbus */
static int bthf_init (sd_bus_message *m, void *userdata, sd_bus_error *ret_error);
static int bthf_connect (sd_bus_message *m, void *userdata, sd_bus_error *ret_error);
static int bthf_disconnect (sd_bus_message *m, void *userdata, sd_bus_error *ret_error);
static int bthf_connect_audio (sd_bus_message *m, void *userdata, sd_bus_error *ret_error);
static int bthf_disconnect_audio (sd_bus_message *m, void *userdata, sd_bus_error *ret_error);
static int bthf_start_voice_recognition (sd_bus_message *m, void *userdata, sd_bus_error *ret_error);
static int bthf_stop_voice_recognition (sd_bus_message *m, void *userdata, sd_bus_error *ret_error);
static int bthf_volume_control (sd_bus_message *m, void *userdata, sd_bus_error *ret_error);
static int bthf_device_status_notification (sd_bus_message *m, void *userdata, sd_bus_error *ret_error);
static int bthf_cops_response (sd_bus_message *m, void *userdata, sd_bus_error *ret_error);
static int bthf_cind_response (sd_bus_message *m, void *userdata, sd_bus_error *ret_error);
static int bthf_formatted_at_response (sd_bus_message *m, void *userdata, sd_bus_error *ret_error);
static int bthf_at_response (sd_bus_message *m, void *userdata, sd_bus_error *ret_error);
static int bthf_clcc_response (sd_bus_message *m, void *userdata, sd_bus_error *ret_error);
static int bthf_phone_state_change (sd_bus_message *m, void *userdata, sd_bus_error *ret_error);
static int bthf_cleanup (sd_bus_message *m, void *userdata, sd_bus_error *ret_error);
static int bthf_set_sco_allowed (sd_bus_message *m, void *userdata, sd_bus_error *ret_error);
static int bthf_send_bsir(sd_bus_message *m, void *userdata, sd_bus_error *ret_error);
static int bthf_set_active_device(sd_bus_message *m, void *userdata, sd_bus_error *ret_error);

/* callbacks */
static void _bthf_connection_state_callback(bthf_connection_state_t state, RawAddress *bd_addr);
static void _bthf_audio_state_callback(bthf_audio_state_t state, RawAddress *bd_addr);
static void _bthf_vr_cmd_callback(bthf_vr_state_t state, RawAddress *bd_addr);
static void _bthf_answer_call_cmd_callback(RawAddress *bd_addr);
static void _bthf_hangup_call_cmd_callback(RawAddress *bd_addr);
static void _bthf_volume_cmd_callback(bthf_volume_type_t type, int volume, RawAddress *bd_addr);
static void _bthf_dial_call_cmd_callback(char *number, RawAddress *bd_addr);
static void _bthf_dtmf_cmd_callback(char tone, RawAddress *bd_addr);
static void _bthf_nrec_cmd_callback(bthf_nrec_t nrec, RawAddress *bd_addr);
static void _bthf_wbs_callback(bthf_wbs_config_t wbs, RawAddress *bd_addr);
static void _bthf_chld_cmd_callback(bthf_chld_type_t chld, RawAddress *bd_addr);
static void _bthf_cnum_cmd_callback(RawAddress *bd_addr);
static void _bthf_cind_cmd_callback(RawAddress *bd_addr);
static void _bthf_cops_cmd_callback(RawAddress *bd_addr);
static void _bthf_clcc_cmd_callback (RawAddress *bd_addr);
static void _bthf_unknown_at_cmd_callback(char *at_string, RawAddress *bd_addr);
static void _bthf_key_pressed_cmd_callback(RawAddress *bd_addr);
static void _bthf_bind_cmd_callback(char *at_string, RawAddress *bd_addr);
static void _bthf_biev_cmd_callback(bthf_hf_ind_type_t ind_id, int ind_value, RawAddress *bd_addr);

/* vendor interface */
static int bthf_init_vendor (sd_bus_message *m, void *userdata, sd_bus_error *ret_error);
static int bthf_bind_response_vendor (sd_bus_message *m, void *userdata, sd_bus_error *ret_error);
static int bthf_bind_string_response_vendor (sd_bus_message *m, void *userdata, sd_bus_error *ret_error);
static int bthf_cleanup_vendor (sd_bus_message *m, void *userdata, sd_bus_error *ret_error);
/* vendor callback */
static void _bthf_bind_cmd_vendor_callback (char* hf_ind, bthf_vendor_bind_type_t type, bt_bdaddr_t *bd_addr);
static void _bthf_biev_cmd_vendor_callback (char* hf_ind_val, bt_bdaddr_t *bd_addr);

/*hfp ag callback instance */
static bthf_callbacks_t bthf_callbacks 
{
	sizeof(bthf_callbacks),
	_bthf_connection_state_callback,
	_bthf_audio_state_callback,
	_bthf_vr_cmd_callback,
	_bthf_answer_call_cmd_callback,
	_bthf_hangup_call_cmd_callback,
	_bthf_volume_cmd_callback,
	_bthf_dial_call_cmd_callback,
	_bthf_dtmf_cmd_callback,
	_bthf_nrec_cmd_callback,
	_bthf_wbs_callback,
	_bthf_chld_cmd_callback,
	_bthf_cnum_cmd_callback,
	_bthf_cind_cmd_callback,
	_bthf_cops_cmd_callback,
	_bthf_clcc_cmd_callback,
	_bthf_unknown_at_cmd_callback,
	_bthf_bind_cmd_callback,
	_bthf_biev_cmd_callback,
	_bthf_key_pressed_cmd_callback
};

/* vendor callback instance */
bthf_vendor_callbacks_t bthf_vendor_callbacks = {
    /** set to sizeof(BtHfVendorCallbacks) */
    sizeof(bthf_vendor_callbacks),
    _bthf_bind_cmd_vendor_callback,
    _bthf_biev_cmd_vendor_callback
};

static const bt_interface_t *bluetooth_interface = NULL;
static const bthf_interface_t *sBtHfpAgInterface = NULL;
static const bthf_vendor_interface_t *sBtHfpAgVendorInterface = NULL;

// use the sdbus instance btdaemon created.
extern sd_bus *g_sdbus;

static sd_bus *g_sdbus_call = nullptr;
static int g_stop_dbus_fd = -1;
static bool g_dbus_running = true;
static bool g_hfpag_initialized = false;

static RawAddress str2addr(string address) {
  RawAddress bd_addr;
  RawAddress::FromString(std::string(address), bd_addr);
  return bd_addr;
}

/**/
static int bthf_init (sd_bus_message *m, void *userdata, sd_bus_error *ret_error)
{
	//bthf_callbacks_t* callbacks;
	int max_hf_clients;
	int inband_ringing_supported;
	//
	int rtn, res;
	res = sd_bus_reply_method_return(m, nullptr);
	rtn = sd_bus_message_read(m, "ii", &max_hf_clients, &inband_ringing_supported);

	if (rtn < 0) {
	  ALOGE(LOGTAG "::%s Failed to read parameters: %d - %s\n", __func__, -rtn, strerror(-rtn));
	} else {
	  ALOGD(LOGTAG "::%s max_hf_clients:%d inband_ringing_supported: %d", __func__, max_hf_clients, inband_ringing_supported);
	  if (sBtHfpAgInterface) {
	    sBtHfpAgInterface->init(&bthf_callbacks, max_hf_clients, (inband_ringing_supported != 0)?true:false);
		g_hfpag_initialized = true;
	  }
	}
	return BT_STATUS_SUCCESS;
}
static int bthf_connect (sd_bus_message *m, void *userdata, sd_bus_error *ret_error)
{
	RawAddress bd_addr;
	//
	int rtn, res;
	const char *str_get;

	res = sd_bus_reply_method_return(m, nullptr);
	rtn = sd_bus_message_read( m, "s", &str_get);
	
	if( rtn < 0 ) {
	  ALOGE(LOGTAG "::%s Failed to read parameters: %d - %s\n", __func__, -rtn, strerror(-rtn));
	}
	else  {
	  bd_addr = str2addr(str_get);
	  ALOGD(LOGTAG "::%s bd_addr:%s", __func__, str_get);
	
	  if (sBtHfpAgInterface) sBtHfpAgInterface->connect(&bd_addr);
	}
	return res;
}
static int bthf_disconnect (sd_bus_message *m, void *userdata, sd_bus_error *ret_error)
{
	RawAddress bd_addr;
	//
	int rtn, res;
	const char *str_get;

	res = sd_bus_reply_method_return(m, nullptr);
	rtn = sd_bus_message_read( m, "s", &str_get);
	
	if( rtn < 0 ) {
	  ALOGE(LOGTAG "::%s Failed to read parameters: %d - %s\n", __func__, -rtn, strerror(-rtn));
	}
	else  {
	  bd_addr = str2addr(str_get);
	  ALOGD(LOGTAG "::%s bd_addr:%s", __func__, str_get);
	
	  if (sBtHfpAgInterface) 
	  {
	  	bt_status_t status = sBtHfpAgInterface->disconnect(&bd_addr);
		if (status != BT_STATUS_SUCCESS)
          ALOGE(LOGTAG "::%s error: %d", __func__, status);
	  }
	}
	return res;
}
static int bthf_connect_audio (sd_bus_message *m, void *userdata, sd_bus_error *ret_error)
{
	RawAddress bd_addr;
	//
	int rtn, res;
	const char *str_get;

	res = sd_bus_reply_method_return(m, nullptr);
	rtn = sd_bus_message_read( m, "s", &str_get);
	
	if( rtn < 0 ) {
	  ALOGE(LOGTAG "::%s Failed to read parameters: %d - %s\n", __func__, -rtn, strerror(-rtn));
	}
	else  {
	  bd_addr = str2addr(str_get);
	  ALOGD(LOGTAG "::%s bd_addr:%s", __func__, str_get);
	
	  if (sBtHfpAgInterface) 
	  {
	  	bt_status_t status = sBtHfpAgInterface->connect_audio(&bd_addr);
		if (status != BT_STATUS_SUCCESS)
          ALOGE(LOGTAG "::%s error: %d", __func__, status);
	  }
	}
	return res;
}
static int bthf_disconnect_audio (sd_bus_message *m, void *userdata, sd_bus_error *ret_error)
{
	RawAddress bd_addr;
	//
	int rtn, res;
	const char *str_get;

	res = sd_bus_reply_method_return(m, nullptr);
	rtn = sd_bus_message_read( m, "s", &str_get);
	
	if( rtn < 0 ) {
	  ALOGE(LOGTAG "::%s Failed to read parameters: %d - %s\n", __func__, -rtn, strerror(-rtn));
	}
	else  {
	  bd_addr = str2addr(str_get);
	  ALOGD(LOGTAG "::%s bd_addr:%s", __func__, str_get);
	
	  if (sBtHfpAgInterface) 
	  {
	  	bt_status_t status = sBtHfpAgInterface->disconnect_audio(&bd_addr);
		if (status != BT_STATUS_SUCCESS)
          ALOGE(LOGTAG "::%s error: %d", __func__, status);
	  }
	}
	return res;	
}
static int bthf_start_voice_recognition (sd_bus_message *m, void *userdata, sd_bus_error *ret_error)
{
	RawAddress bd_addr;
	//
	int rtn, res;
	const char *str_get;

	res = sd_bus_reply_method_return(m, nullptr);
	rtn = sd_bus_message_read( m, "s", &str_get);
	
	if( rtn < 0 ) {
	  ALOGE(LOGTAG "::%s Failed to read parameters: %d - %s\n", __func__, -rtn, strerror(-rtn));
	}
	else  {
	  bd_addr = str2addr(str_get);
	  ALOGD(LOGTAG "::%s bd_addr:%s", __func__, str_get);
	  if (sBtHfpAgInterface) 
	  {
	  	bt_status_t status = sBtHfpAgInterface->start_voice_recognition(&bd_addr);
		if (status != BT_STATUS_SUCCESS)
          ALOGE(LOGTAG "::%s error: %d", __func__, status);
	  }
	}
	return res;	
}
static int bthf_stop_voice_recognition (sd_bus_message *m, void *userdata, sd_bus_error *ret_error)
{
	RawAddress bd_addr;
	//
	int rtn, res;
	const char *str_get;

	res = sd_bus_reply_method_return(m, nullptr);
	rtn = sd_bus_message_read( m, "s", &str_get);
	
	if( rtn < 0 ) {
	  ALOGE(LOGTAG "::%s Failed to read parameters: %d - %s\n", __func__, -rtn, strerror(-rtn));
	}
	else  {
	  bd_addr = str2addr(str_get);
	  ALOGD(LOGTAG "::%s bd_addr:%s", __func__, str_get);
	  if (sBtHfpAgInterface) 
	  {
	  	bt_status_t status = sBtHfpAgInterface->stop_voice_recognition(&bd_addr);
		if (status != BT_STATUS_SUCCESS)
          ALOGE(LOGTAG "::%s error: %d", __func__, status);
	  }
	}
	return res;	
}
static int bthf_volume_control (sd_bus_message *m, void *userdata, sd_bus_error *ret_error)
{
	bthf_volume_type_t type; int volume;
	RawAddress bd_addr;
	//
	int rtn, res;
	const char *str_get;

	res = sd_bus_reply_method_return(m, nullptr);
	rtn = sd_bus_message_read( m, "iis", &type, &volume, &str_get);
	
	if( rtn < 0 ) {
	  ALOGE(LOGTAG "::%s Failed to read parameters: %d - %s\n", __func__, -rtn, strerror(-rtn));
	}
	else  {
	  bd_addr = str2addr(str_get);
	  ALOGD(LOGTAG "::%s type:%d, volume:%d, bd_addr:%s", __func__, type, volume, str_get);
	  if (sBtHfpAgInterface) 
	  {
	  	bt_status_t status = sBtHfpAgInterface->volume_control(type, volume, &bd_addr);
		if (status != BT_STATUS_SUCCESS)
          ALOGE(LOGTAG "::%s error: %d", __func__, status);
	  }
	}
	return res;	
}
static int bthf_device_status_notification (sd_bus_message *m, void *userdata, sd_bus_error *ret_error)
{
	bthf_network_state_t ntk_state;
	bthf_service_type_t svc_type;
	int signal; 
	int batt_chg; 
	RawAddress bd_addr;
	//
	int rtn, res;
	const char *str_get;

	res = sd_bus_reply_method_return(m, nullptr);
	rtn = sd_bus_message_read( m, "iiiis", &ntk_state, &svc_type, &signal, &batt_chg, &str_get);
	
	if( rtn < 0 ) {
	  ALOGE(LOGTAG "::%s Failed to read parameters: %d - %s\n", __func__, -rtn, strerror(-rtn));
	}
	else  {
	  bd_addr = str2addr(str_get);
	  ALOGD(LOGTAG "::%s bd_addr:%s", __func__, str_get);
	  if (sBtHfpAgInterface) 
	  {
	  	bt_status_t status = sBtHfpAgInterface->device_status_notification(ntk_state, svc_type, signal, batt_chg, &bd_addr);
		if (status != BT_STATUS_SUCCESS)
          ALOGE(LOGTAG "::%s error: %d", __func__, status);
	  }
	}
	return res;	
}

static int bthf_cops_response (sd_bus_message *m, void *userdata, sd_bus_error *ret_error)
{
	const char* cops; 
	RawAddress bd_addr;
	//
	int rtn, res;
	const char *str_get;

	res = sd_bus_reply_method_return(m, nullptr);
	rtn = sd_bus_message_read( m, "ss", &cops, &str_get);
	
	if( rtn < 0 ) {
	  ALOGE(LOGTAG "::%s Failed to read parameters: %d - %s\n", __func__, -rtn, strerror(-rtn));
	}
	else  {
	  bd_addr = str2addr(str_get);
	  ALOGD(LOGTAG "::%s cops:%s, bd_addr:%s", __func__, cops, str_get);
	  if (sBtHfpAgInterface) 
	  {
	  	bt_status_t status = sBtHfpAgInterface->cops_response(cops, &bd_addr);
		if (status != BT_STATUS_SUCCESS)
          ALOGE(LOGTAG "::%s error: %d", __func__, status);
	  }
	}
	return res;	
}
static int bthf_cind_response (sd_bus_message *m, void *userdata, sd_bus_error *ret_error)
{
	int svc; 
	int num_active; 
	int num_held;
	bthf_call_state_t call_setup_state; 
	int signal;
	int roam; 
	int batt_chg; 
	RawAddress bd_addr;
	//
	int rtn, res;
	const char *str_get;

	res = sd_bus_reply_method_return(m, nullptr);
	rtn = sd_bus_message_read( m, "iiiiiiis", &svc, &num_active, &num_held, &call_setup_state, &signal, &roam, &batt_chg, &str_get);
	
	if( rtn < 0 ) {
	  ALOGE(LOGTAG "::%s Failed to read parameters: %d - %s\n", __func__, -rtn, strerror(-rtn));
	}
	else  {
	  bd_addr = str2addr(str_get);
	  ALOGD(LOGTAG "::%s bd_addr:%s", __func__, str_get);
	  if (sBtHfpAgInterface) 
	  {
	  	bt_status_t status = sBtHfpAgInterface->cind_response(svc, num_active, num_held, call_setup_state, signal, roam, batt_chg, &bd_addr);
		if (status != BT_STATUS_SUCCESS)
          ALOGE(LOGTAG "::%s error: %d", __func__, status);
	  }
	}
    return res;
}
static int bthf_formatted_at_response (sd_bus_message *m, void *userdata, sd_bus_error *ret_error)
{
	const char* rsp;
	RawAddress bd_addr;
	//
	int rtn, res;
	const char *str_get;

	res = sd_bus_reply_method_return(m, nullptr);
	rtn = sd_bus_message_read( m, "ss", &rsp, &str_get);
	
	if( rtn < 0 ) {
	  ALOGE(LOGTAG "::%s Failed to read parameters: %d - %s\n", __func__, -rtn, strerror(-rtn));
	}
	else  {
	  bd_addr = str2addr(str_get);
	  ALOGD(LOGTAG "::%s rsp:%s, bd_addr:%s", __func__, rsp, str_get);
	  if (sBtHfpAgInterface) 
	  {
	  	bt_status_t status = sBtHfpAgInterface->formatted_at_response(rsp, &bd_addr);
		if (status != BT_STATUS_SUCCESS)
          ALOGE(LOGTAG "::%s error: %d", __func__, status);
	  }
	}
	return res;	
}
static int bthf_at_response (sd_bus_message *m, void *userdata, sd_bus_error *ret_error)
{
	bthf_at_response_t response_code; 
	int error_code;
	RawAddress bd_addr;
	//
	int rtn, res;
	const char *str_get;

	res = sd_bus_reply_method_return(m, nullptr);
	rtn = sd_bus_message_read( m, "iis", &response_code, &error_code, &str_get);
	
	if( rtn < 0 ) {
	  ALOGE(LOGTAG "::%s Failed to read parameters: %d - %s\n", __func__, -rtn, strerror(-rtn));
	}
	else  {
	  bd_addr = str2addr(str_get);
	  ALOGD(LOGTAG "::%s response_code:%d, error_code:%d, bd_addr:%s", __func__, response_code, error_code, str_get);
	  if (sBtHfpAgInterface) 
	  {
	  	bt_status_t status = sBtHfpAgInterface->at_response(response_code, error_code, &bd_addr);
		if (status != BT_STATUS_SUCCESS)
          ALOGE(LOGTAG "::%s error: %d", __func__, status);
	  }
	}
	return res;	
}
static int bthf_clcc_response (sd_bus_message *m, void *userdata, sd_bus_error *ret_error)
{
	int index; 
	bthf_call_direction_t dir;
	bthf_call_state_t state; 
	bthf_call_mode_t mode;
	bthf_call_mpty_type_t mpty; 
	const char* number;
	bthf_call_addrtype_t type; 
	RawAddress bd_addr;
	//
	int rtn, res;
	const char *str_get;

	res = sd_bus_reply_method_return(m, nullptr);
	rtn = sd_bus_message_read( m, "iiiiisis", &index, &dir, &state, &mode, &mpty, &number, &type, &str_get);
	
	if( rtn < 0 ) {
	  ALOGE(LOGTAG "::%s Failed to read parameters: %d - %s\n", __func__, -rtn, strerror(-rtn));
	}
	else  {
	  bd_addr = str2addr(str_get);
	  ALOGD(LOGTAG "::%s number:%s, bd_addr:%s", __func__, number, str_get);
	  if (sBtHfpAgInterface) 
	  {
	  	bt_status_t status = sBtHfpAgInterface->clcc_response(index, dir, state, mode, mpty, number, type, &bd_addr);
		if (status != BT_STATUS_SUCCESS)
          ALOGE(LOGTAG "::%s error: %d", __func__, status);
	  }
	}
	return res;	
}
static int bthf_phone_state_change (sd_bus_message *m, void *userdata, sd_bus_error *ret_error)
{
	int num_active; 
	int num_held;
	bthf_call_state_t call_setup_state;
	const char* number;
	bthf_call_addrtype_t type;
	RawAddress bd_addr;
	//
	int rtn, res;
	const char *str_get;

	res = sd_bus_reply_method_return(m, nullptr);
	rtn = sd_bus_message_read( m, "iiisis", &num_active, &num_held, &call_setup_state, &number, &type, &str_get);
	
	if( rtn < 0 ) {
	  ALOGE(LOGTAG "::%s Failed to read parameters: %d - %s\n", __func__, -rtn, strerror(-rtn));
	}
	else  {
	  bd_addr = str2addr(str_get);
	  ALOGD(LOGTAG "::%s number:%s, bd_addr:%s", __func__, number, str_get);
	  if (sBtHfpAgInterface) 
	  {
	  	bt_status_t status = sBtHfpAgInterface->phone_state_change(num_active, num_held, call_setup_state, number, type, &bd_addr);
		if (status != BT_STATUS_SUCCESS)
          ALOGE(LOGTAG "::%s error: %d", __func__, status);
	  }
	}
	return res;	
}
static int bthf_cleanup (sd_bus_message *m, void *userdata, sd_bus_error *ret_error)
{
	//
	int res;

	res = sd_bus_reply_method_return(m, nullptr);
	
	ALOGD(LOGTAG "::%s ", __func__);

	if (sBtHfpAgInterface) 
	{
		sBtHfpAgInterface->cleanup();
		sBtHfpAgInterface = NULL; // invalidate the interface
	}
	return res;	
}
static int bthf_set_sco_allowed (sd_bus_message *m, void *userdata, sd_bus_error *ret_error)
{
	int value;
	//
	int rtn, res;

	res = sd_bus_reply_method_return(m, nullptr);
	rtn = sd_bus_message_read( m, "i", &value);
	
	if( rtn < 0 ) {
	  ALOGE(LOGTAG "::%s Failed to read parameters: %d - %s\n", __func__, -rtn, strerror(-rtn));
	}
	else  {
		
	  ALOGD(LOGTAG "::%s value:%d", __func__, value?1:0);
	  if (sBtHfpAgInterface) 
	  {
	  	bt_status_t status = sBtHfpAgInterface->set_sco_allowed((0<value)?true:false);
		if (status != BT_STATUS_SUCCESS)
          ALOGE(LOGTAG "::%s error: %d", __func__, status);
	  }
	}
	return res;		

}
static int bthf_send_bsir(sd_bus_message *m, void *userdata, sd_bus_error *ret_error)
{
	int value; 
	RawAddress bd_addr;
	//
	int rtn, res;
	const char *str_get;

	res = sd_bus_reply_method_return(m, nullptr);
	rtn = sd_bus_message_read( m, "is", &value, &str_get);
	
	if( rtn < 0 ) {
	  ALOGE(LOGTAG "::%s Failed to read parameters: %d - %s\n", __func__, -rtn, strerror(-rtn));
	}
	else  {
	  bd_addr = str2addr(str_get);
	  ALOGD(LOGTAG "::%s value:%d, bd_addr:%s", __func__, value, str_get);
	  if (sBtHfpAgInterface) 
	  {
	  	bt_status_t status = sBtHfpAgInterface->send_bsir((0<value)?true:false, &bd_addr);
		if (status != BT_STATUS_SUCCESS)
          ALOGE(LOGTAG "::%s error: %d", __func__, status);
	  }
	}
	return res;	
}
static int bthf_set_active_device(sd_bus_message *m, void *userdata, sd_bus_error *ret_error)
{
	RawAddress active_device_addr;
	//
	int rtn, res;
	const char *str_get;

	res = sd_bus_reply_method_return(m, nullptr);
	rtn = sd_bus_message_read( m, "s", &str_get);
	
	if( rtn < 0 ) {
	  ALOGE(LOGTAG "::%s Failed to read parameters: %d - %s\n", __func__, -rtn, strerror(-rtn));
	}
	else  {
	  active_device_addr = str2addr(str_get);
	  ALOGD(LOGTAG "::%s bd_addr:%s", __func__, str_get);
	  if (sBtHfpAgInterface) 
	  {
	  	bt_status_t status = sBtHfpAgInterface->set_active_device(&active_device_addr);
		if (status != BT_STATUS_SUCCESS)
          ALOGE(LOGTAG "::%s error: %d", __func__, status);
	  }
	}
	return res;	
}

/*
callbacks for sBtHfpAgInterface->init(&sBluetoothHfpAgCallbacks, 1, true);
*/
static void _bthf_connection_state_callback(bthf_connection_state_t state, RawAddress *bd_addr)
{
	ALOGD(LOGTAG "::%s",__func__);
	int rtn;
	sd_bus_message *m = NULL;
	rtn = sd_bus_call_method(g_sdbus_call,
		   DBUS_B_SVC_NAME,			  /* service to contact */
		   DBUS_B_OBJ_PATH, 		  /* object path */
		   DBUS_B_IF_NAME,		  /* interface name */
		   __func__,					  /* method name */
		   NULL,						  /* object to return error in */
		   &m,							  /* return message on success */
		   "is",						  /* input signature */
		   state,
		   bd_addr->ToString().c_str());			  
	CHECK_DBUS_CALL_RESULT( rtn, m );
}

/** Callback for audio connection state change.
 *  state will have one of the values from BtHfAudioState
 */
static void _bthf_audio_state_callback(bthf_audio_state_t state, RawAddress *bd_addr)
{
	ALOGD(LOGTAG "::%s",__func__);
	int rtn;
	sd_bus_message *m = NULL;
	rtn = sd_bus_call_method(g_sdbus_call,
		   DBUS_B_SVC_NAME,			  /* service to contact */
		   DBUS_B_OBJ_PATH, 		  /* object path */
		   DBUS_B_IF_NAME,		  /* interface name */
		   __func__,					  /* method name */
		   NULL,						  /* object to return error in */
		   &m,							  /* return message on success */
		   "is",						  /* input signature */
		   state,
		   bd_addr->ToString().c_str());			  
	CHECK_DBUS_CALL_RESULT( rtn, m );

}

/** Callback for VR connection state change.
 *  state will have one of the values from BtHfVRState
 */
static void _bthf_vr_cmd_callback(bthf_vr_state_t state, RawAddress *bd_addr)
{
	ALOGD(LOGTAG "::%s",__func__);
	int rtn;
	sd_bus_message *m = NULL;
	rtn = sd_bus_call_method(g_sdbus_call,
		   DBUS_B_SVC_NAME,			  /* service to contact */
		   DBUS_B_OBJ_PATH, 		  /* object path */
		   DBUS_B_IF_NAME,		  /* interface name */
		   __func__,					  /* method name */
		   NULL,						  /* object to return error in */
		   &m,							  /* return message on success */
		   "is",						  /* input signature */
		   state,
		   bd_addr->ToString().c_str());			  
	CHECK_DBUS_CALL_RESULT( rtn, m );
}


/** Callback for answer incoming call (ATA)
 */
static void _bthf_answer_call_cmd_callback(RawAddress *bd_addr)
{
	ALOGD(LOGTAG "::%s",__func__);
	int rtn;
	sd_bus_message *m = NULL;
	rtn = sd_bus_call_method(g_sdbus_call,
		   DBUS_B_SVC_NAME,			  /* service to contact */
		   DBUS_B_OBJ_PATH, 		  /* object path */
		   DBUS_B_IF_NAME,		  /* interface name */
		   __func__,					  /* method name */
		   NULL,						  /* object to return error in */
		   &m,							  /* return message on success */
		   "s",						  /* input signature */
		   bd_addr->ToString().c_str());			  
	CHECK_DBUS_CALL_RESULT( rtn, m );
}


/** Callback for disconnect call (AT+CHUP)
 */
static void _bthf_hangup_call_cmd_callback(RawAddress *bd_addr)
{
	ALOGD(LOGTAG "::%s",__func__);
	int rtn;
	sd_bus_message *m = NULL;
	rtn = sd_bus_call_method(g_sdbus_call,
		   DBUS_B_SVC_NAME,			  /* service to contact */
		   DBUS_B_OBJ_PATH, 		  /* object path */
		   DBUS_B_IF_NAME,		  /* interface name */
		   __func__,					  /* method name */
		   NULL,						  /* object to return error in */
		   &m,							  /* return message on success */
		   "s",						  /* input signature */
		   bd_addr->ToString().c_str());			  
	CHECK_DBUS_CALL_RESULT( rtn, m );
}

/** Callback for disconnect call (AT+CHUP)
 *  type will denote Speaker/Mic gain (BtHfVolumeControl).
 */
static void _bthf_volume_cmd_callback(bthf_volume_type_t type, int volume, RawAddress *bd_addr)
{
	ALOGD(LOGTAG "::%s",__func__);
	int rtn;
	sd_bus_message *m = NULL;
	rtn = sd_bus_call_method(g_sdbus_call,
		   DBUS_B_SVC_NAME,			  /* service to contact */
		   DBUS_B_OBJ_PATH, 		  /* object path */
		   DBUS_B_IF_NAME,		  /* interface name */
		   __func__,					  /* method name */
		   NULL,						  /* object to return error in */
		   &m,							  /* return message on success */
		   "iis",						  /* input signature */
		   type,
		   volume,
		   bd_addr->ToString().c_str());			  
	CHECK_DBUS_CALL_RESULT( rtn, m );
}

/** Callback for dialing an outgoing call
 *  If number is NULL, redial
 */
static void _bthf_dial_call_cmd_callback(char *number, RawAddress *bd_addr)
{
	ALOGD(LOGTAG "::%s",__func__);
	int rtn;
	sd_bus_message *m = NULL;
	rtn = sd_bus_call_method(g_sdbus_call,
		   DBUS_B_SVC_NAME,			  /* service to contact */
		   DBUS_B_OBJ_PATH, 		  /* object path */
		   DBUS_B_IF_NAME,		  /* interface name */
		   __func__,					  /* method name */
		   NULL,						  /* object to return error in */
		   &m,							  /* return message on success */
		   "ss",						  /* input signature */
		   number,
		   bd_addr->ToString().c_str());			  
	CHECK_DBUS_CALL_RESULT( rtn, m );
}

/** Callback for sending DTMF tones
 *  tone contains the dtmf character to be sent
 */
static void _bthf_dtmf_cmd_callback(char tone, RawAddress *bd_addr)
{
	ALOGD(LOGTAG "::%s",__func__);
	int rtn;
	sd_bus_message *m = NULL;
	rtn = sd_bus_call_method(g_sdbus_call,
		   DBUS_B_SVC_NAME,			  /* service to contact */
		   DBUS_B_OBJ_PATH, 		  /* object path */
		   DBUS_B_IF_NAME,		  /* interface name */
		   __func__,					  /* method name */
		   NULL,						  /* object to return error in */
		   &m,							  /* return message on success */
		   "ys",						  /* input signature */
		   tone,
		   bd_addr->ToString().c_str());			  
	CHECK_DBUS_CALL_RESULT( rtn, m );
}

/** Callback for enabling/disabling noise reduction/echo cancellation
 *  value will be 1 to enable, 0 to disable
 */
static void _bthf_nrec_cmd_callback(bthf_nrec_t nrec, RawAddress *bd_addr)
{
	ALOGD(LOGTAG "::%s",__func__);
	int rtn;
	sd_bus_message *m = NULL;
	rtn = sd_bus_call_method(g_sdbus_call,
		   DBUS_B_SVC_NAME,			  /* service to contact */
		   DBUS_B_OBJ_PATH, 		  /* object path */
		   DBUS_B_IF_NAME,		  /* interface name */
		   __func__,					  /* method name */
		   NULL,						  /* object to return error in */
		   &m,							  /* return message on success */
		   "is",						  /* input signature */
		   nrec,
		   bd_addr->ToString().c_str());			  
	CHECK_DBUS_CALL_RESULT( rtn, m );
}

/** Callback for AT+BCS and event from BAC
 *  WBS enable, WBS disable
 */
static void _bthf_wbs_callback(bthf_wbs_config_t wbs, RawAddress *bd_addr)
{
	ALOGD(LOGTAG "::%s",__func__);
	int rtn;
	sd_bus_message *m = NULL;
	rtn = sd_bus_call_method(g_sdbus_call,
		   DBUS_B_SVC_NAME,			  /* service to contact */
		   DBUS_B_OBJ_PATH, 		  /* object path */
		   DBUS_B_IF_NAME,		  /* interface name */
		   __func__,					  /* method name */
		   NULL,						  /* object to return error in */
		   &m,							  /* return message on success */
		   "is",						  /* input signature */
		   wbs,
		   bd_addr->ToString().c_str());			  
	CHECK_DBUS_CALL_RESULT( rtn, m );
}

/** Callback for call hold handling (AT+CHLD)
 *  value will contain the call hold command (0, 1, 2, 3)
 */
static void _bthf_chld_cmd_callback(bthf_chld_type_t chld, RawAddress *bd_addr)
{
	ALOGD(LOGTAG "::%s",__func__);
	int rtn;
	sd_bus_message *m = NULL;
	rtn = sd_bus_call_method(g_sdbus_call,
		   DBUS_B_SVC_NAME,			  /* service to contact */
		   DBUS_B_OBJ_PATH, 		  /* object path */
		   DBUS_B_IF_NAME,		  /* interface name */
		   __func__,					  /* method name */
		   NULL,						  /* object to return error in */
		   &m,							  /* return message on success */
		   "is",						  /* input signature */
		   chld,
		   bd_addr->ToString().c_str());			  
	CHECK_DBUS_CALL_RESULT( rtn, m );
}

/** Callback for CNUM (subscriber number)
 */
static void _bthf_cnum_cmd_callback(RawAddress *bd_addr)
{
	ALOGD(LOGTAG "::%s",__func__);
	int rtn;
	sd_bus_message *m = NULL;
	rtn = sd_bus_call_method(g_sdbus_call,
		   DBUS_B_SVC_NAME,			  /* service to contact */
		   DBUS_B_OBJ_PATH, 		  /* object path */
		   DBUS_B_IF_NAME,		  /* interface name */
		   __func__,					  /* method name */
		   NULL,						  /* object to return error in */
		   &m,							  /* return message on success */
		   "s",						  /* input signature */
		   bd_addr->ToString().c_str());			  
	CHECK_DBUS_CALL_RESULT( rtn, m );
}

/** Callback for indicators (CIND)
 */
static void _bthf_cind_cmd_callback(RawAddress *bd_addr)
{
	ALOGD(LOGTAG "::%s",__func__);
	int rtn;
	sd_bus_message *m = NULL;
	rtn = sd_bus_call_method(g_sdbus_call,
		   DBUS_B_SVC_NAME,			  /* service to contact */
		   DBUS_B_OBJ_PATH, 		  /* object path */
		   DBUS_B_IF_NAME,		  /* interface name */
		   __func__,					  /* method name */
		   NULL,						  /* object to return error in */
		   &m,							  /* return message on success */
		   "s",						  /* input signature */
		   bd_addr->ToString().c_str());			  
	CHECK_DBUS_CALL_RESULT( rtn, m );
}

/** Callback for operator selection (COPS)
 */
static void _bthf_cops_cmd_callback(RawAddress *bd_addr)
{
	ALOGD(LOGTAG "::%s",__func__);
	int rtn;
	sd_bus_message *m = NULL;
	rtn = sd_bus_call_method(g_sdbus_call,
		   DBUS_B_SVC_NAME,			  /* service to contact */
		   DBUS_B_OBJ_PATH, 		  /* object path */
		   DBUS_B_IF_NAME,		  /* interface name */
		   __func__,					  /* method name */
		   NULL,						  /* object to return error in */
		   &m,							  /* return message on success */
		   "s",						  /* input signature */
		   bd_addr->ToString().c_str());			  
	CHECK_DBUS_CALL_RESULT( rtn, m );
}

/** Callback for call list (AT+CLCC)
 */
static void _bthf_clcc_cmd_callback (RawAddress *bd_addr)
{
	ALOGD(LOGTAG "::%s",__func__);
	int rtn;
	sd_bus_message *m = NULL;
	rtn = sd_bus_call_method(g_sdbus_call,
		   DBUS_B_SVC_NAME,			  /* service to contact */
		   DBUS_B_OBJ_PATH, 		  /* object path */
		   DBUS_B_IF_NAME,		  /* interface name */
		   __func__,					  /* method name */
		   NULL,						  /* object to return error in */
		   &m,							  /* return message on success */
		   "s",						  /* input signature */
		   bd_addr->ToString().c_str());			  
	CHECK_DBUS_CALL_RESULT( rtn, m );
}

/** Callback for unknown AT command recd from HF
 *  at_string will contain the unparsed AT string
 */
static void _bthf_unknown_at_cmd_callback(char *at_string, RawAddress *bd_addr)
{
	ALOGD(LOGTAG "::%s",__func__);
	int rtn;
	sd_bus_message *m = NULL;
	rtn = sd_bus_call_method(g_sdbus_call,
		   DBUS_B_SVC_NAME,			  /* service to contact */
		   DBUS_B_OBJ_PATH, 		  /* object path */
		   DBUS_B_IF_NAME,		  /* interface name */
		   __func__,					  /* method name */
		   NULL,						  /* object to return error in */
		   &m,							  /* return message on success */
		   "ss",						  /* input signature */
		   at_string,
		   bd_addr->ToString().c_str());			  
	CHECK_DBUS_CALL_RESULT( rtn, m );
}

/** Callback for keypressed (HSP) event.
 */
static void _bthf_key_pressed_cmd_callback(RawAddress *bd_addr)
{
	ALOGD(LOGTAG "::%s",__func__);
	int rtn;
	sd_bus_message *m = NULL;
	rtn = sd_bus_call_method(g_sdbus_call,
		   DBUS_B_SVC_NAME,			  /* service to contact */
		   DBUS_B_OBJ_PATH, 		  /* object path */
		   DBUS_B_IF_NAME,		  /* interface name */
		   __func__,					  /* method name */
		   NULL,						  /* object to return error in */
		   &m,							  /* return message on success */
		   "s",						  /* input signature */
		   bd_addr->ToString().c_str());			  
	CHECK_DBUS_CALL_RESULT( rtn, m );
}

/** Callback for BIND. Pass the remote HF Indicators supported.
 */
static void _bthf_bind_cmd_callback(char *at_string, RawAddress *bd_addr)
{
	ALOGD(LOGTAG "::%s",__func__);
	int rtn;
	sd_bus_message *m = NULL;
	rtn = sd_bus_call_method(g_sdbus_call,
		   DBUS_B_SVC_NAME,			  /* service to contact */
		   DBUS_B_OBJ_PATH, 		  /* object path */
		   DBUS_B_IF_NAME,		  /* interface name */
		   __func__,					  /* method name */
		   NULL,						  /* object to return error in */
		   &m,							  /* return message on success */
		   "ss",						  /* input signature */
		   at_string,
		   bd_addr->ToString().c_str());			  
	CHECK_DBUS_CALL_RESULT( rtn, m );
}

/** Callback for BIEV. Pass the change in the Remote HF indicator values
 */
static void _bthf_biev_cmd_callback(bthf_hf_ind_type_t ind_id, int ind_value, RawAddress *bd_addr)
{
	ALOGD(LOGTAG "::%s",__func__);
	int rtn;
	sd_bus_message *m = NULL;
	rtn = sd_bus_call_method(g_sdbus_call,
		   DBUS_B_SVC_NAME,			  /* service to contact */
		   DBUS_B_OBJ_PATH, 		  /* object path */
		   DBUS_B_IF_NAME,		  /* interface name */
		   __func__,					  /* method name */
		   NULL,						  /* object to return error in */
		   &m,							  /* return message on success */
		   "iis",						  /* input signature */
		   (int)ind_id,						  /* parameters */
		   ind_value,
		   bd_addr->ToString().c_str());			  
	CHECK_DBUS_CALL_RESULT( rtn, m );
}

/*****************************************************************************************************************************
sBtHfpAgVendorInterface = (bthf_vendor_interface_t *)bluetooth_interface->
	get_profile_interface(BT_PROFILE_HANDSFREE_VENDOR_ID);
*/
static int bthf_init_vendor (sd_bus_message *m, void *userdata, sd_bus_error *ret_error)
{
	//
	ALOGD(LOGTAG "::%s", __func__);
	int res;
	res = sd_bus_reply_method_return(m, nullptr);

	if (sBtHfpAgVendorInterface) 
	{
		bt_status_t status = sBtHfpAgVendorInterface->init_vendor(&bthf_vendor_callbacks);
	if (status != BT_STATUS_SUCCESS)
	  ALOGE(LOGTAG "::%s error: %d", __func__, status);
	}
	return res;	
}
/** Response for BIND READ command and activation/deactivation of  HF indicator */
static int bthf_bind_response_vendor (sd_bus_message *m, void *userdata, sd_bus_error *ret_error)
{
	ALOGD(LOGTAG "::%s", __func__);
	int anum; 
	bthf_vendor_hf_indicator_status_t ind_status;
	bt_bdaddr_t bd_addr;
	//
	int rtn, res;
	const char *str_get;

	res = sd_bus_reply_method_return(m, nullptr);
	rtn = sd_bus_message_read( m, "iis", &anum, &ind_status, &str_get);
	
	if( rtn < 0 ) {
	  ALOGE(LOGTAG "::%s Failed to read parameters: %d - %s\n", __func__, -rtn, strerror(-rtn));
	}
	else  {
	  bd_addr = str2addr(str_get);
	  ALOGD(LOGTAG "::%s bd_addr:%s", __func__, str_get);
	  if (sBtHfpAgVendorInterface) 
	  {
	  	bt_status_t status = sBtHfpAgVendorInterface->bind_response_vendor(anum, ind_status, &bd_addr);
		if (status != BT_STATUS_SUCCESS)
          ALOGE(LOGTAG "::%s error: %d", __func__, status);
	  }
	}
	return res;	
}
/** Response for BIND TEST command */
static int bthf_bind_string_response_vendor (sd_bus_message *m, void *userdata, sd_bus_error *ret_error)
{
	ALOGD(LOGTAG "::%s", __func__);
	const char* result;
	bt_bdaddr_t bd_addr;
	//
	int rtn, res;
	const char *str_get;

	res = sd_bus_reply_method_return(m, nullptr);
	rtn = sd_bus_message_read( m, "ss", &result, &str_get);
	
	if( rtn < 0 ) {
	  ALOGE(LOGTAG "::%s Failed to read parameters: %d - %s\n", __func__, -rtn, strerror(-rtn));
	}
	else  {
	  bd_addr = str2addr(str_get);
	  ALOGD(LOGTAG "::%s bd_addr:%s", __func__, str_get);
	  if (sBtHfpAgVendorInterface) 
	  {
	    bt_status_t status = sBtHfpAgVendorInterface->bind_string_response_vendor(result, &bd_addr);
	    if (status != BT_STATUS_SUCCESS) {ALOGE(LOGTAG "::%s error: %d", __func__, status);}
	  }
	}
	return res;	
}
/** Closes the hf vednor interface. */
static int bthf_cleanup_vendor (sd_bus_message *m, void *userdata, sd_bus_error *ret_error)
{
	ALOGD(LOGTAG "::%s", __func__);
	//
	int rtn, res;

	res = sd_bus_reply_method_return(m, nullptr);
	if (sBtHfpAgVendorInterface) {
		sBtHfpAgVendorInterface->cleanup_vendor();
		sBtHfpAgVendorInterface = NULL; // invalidate interface
	}
	return res;	
}
/** Vendor callback for HF indicators (BIND)
 */
static void _bthf_bind_cmd_vendor_callback (char* hf_ind, bthf_vendor_bind_type_t type, bt_bdaddr_t *bd_addr)
{
	ALOGD(LOGTAG "::%s",__func__);
	int rtn;
	sd_bus_message *m = NULL;
	rtn = sd_bus_call_method(g_sdbus_call,
		   DBUS_B_SVC_NAME,			  /* service to contact */
		   DBUS_B_OBJ_PATH, 		  /* object path */
		   DBUS_B_IF_NAME,		  /* interface name */
		   __func__,					  /* method name */
		   NULL,						  /* object to return error in */
		   &m,							  /* return message on success */
		   "sis",						  /* input signature */
		   hf_ind,						  /* parameters */
		   type,
		   bd_addr->ToString().c_str());			  
	CHECK_DBUS_CALL_RESULT( rtn, m );
}
/** Vendor callback for HF indicator value (BIEV)
 */
static void _bthf_biev_cmd_vendor_callback (char* hf_ind_val, bt_bdaddr_t *bd_addr)
{
	ALOGD(LOGTAG "::%s",__func__);
	int rtn;
	sd_bus_message *m = NULL;
	rtn = sd_bus_call_method(g_sdbus_call,
		   DBUS_B_SVC_NAME,			  /* service to contact */
		   DBUS_B_OBJ_PATH, 		  /* object path */
		   DBUS_B_IF_NAME,		  /* interface name */
		   __func__,					  /* method name */
		   NULL,						  /* object to return error in */
		   &m,							  /* return message on success */
		   "ss",						  /* input signature */
		   hf_ind_val,						  /* parameters */
		   bd_addr->ToString().c_str());			  
	CHECK_DBUS_CALL_RESULT( rtn, m );
}

/******************************************************************************************************************************
   public interface:
*/

void hfpag_dbus_process (void *ptr)
{
  int rtn;
  struct pollfd fds[2];

  fds[0].fd = g_stop_dbus_fd;
  fds[0].events = POLLIN;

  fds[1].fd = sd_bus_get_fd(g_sdbus);
  fds[1].events = POLLIN;

  while (g_dbus_running)
  {
    rtn = sd_bus_process(g_sdbus, NULL);
    if (rtn < 0)
    {
      ALOGE(LOGTAG "::%s Error : sd_bus_process() : %d", __func__, rtn);
      break;
    }

    if (rtn > 0)
      continue;

    poll(fds, 2, -1);
    if (fds[0].revents & POLLIN)
    {
      ALOGD(LOGTAG "::%s Stop triggered, exiting process system bus", __func__);
      break;
    }
  }
  ALOGD(LOGTAG "::%s exit", __func__);
}


int hfpag_interface_a_init (const bt_interface_t *bluetooth_interface)
{
  //init dbus and HAL
  //init dbus
  static const sd_bus_vtable dbus_vtable[] = {
  SD_BUS_VTABLE_START(0),
  /*hf_ag*/
  SD_BUS_METHOD("bthf_init", "ii", nullptr, bthf_init, SD_BUS_VTABLE_UNPRIVILEGED),
  SD_BUS_METHOD("bthf_connect", "s", nullptr, bthf_connect, SD_BUS_VTABLE_UNPRIVILEGED),
  SD_BUS_METHOD("bthf_disconnect", "s", nullptr, bthf_disconnect, SD_BUS_VTABLE_UNPRIVILEGED),
  SD_BUS_METHOD("bthf_connect_audio", "s", nullptr, bthf_connect_audio, SD_BUS_VTABLE_UNPRIVILEGED),
  SD_BUS_METHOD("bthf_disconnect_audio", "s", nullptr, bthf_disconnect_audio, SD_BUS_VTABLE_UNPRIVILEGED),
  SD_BUS_METHOD("bthf_start_voice_recognition", "s", nullptr, bthf_start_voice_recognition, SD_BUS_VTABLE_UNPRIVILEGED),
  SD_BUS_METHOD("bthf_stop_voice_recognition", "s", nullptr, bthf_stop_voice_recognition, SD_BUS_VTABLE_UNPRIVILEGED),
  SD_BUS_METHOD("bthf_volume_control", "iis", nullptr, bthf_volume_control, SD_BUS_VTABLE_UNPRIVILEGED),
  SD_BUS_METHOD("bthf_device_status_notification", "iiiis", nullptr, bthf_device_status_notification, SD_BUS_VTABLE_UNPRIVILEGED),
  SD_BUS_METHOD("bthf_cops_response", "ss", nullptr, bthf_cops_response, SD_BUS_VTABLE_UNPRIVILEGED),
  SD_BUS_METHOD("bthf_cind_response", "iiiiiiis", nullptr, bthf_cind_response, SD_BUS_VTABLE_UNPRIVILEGED),
  SD_BUS_METHOD("bthf_formatted_at_response", "ss", nullptr, bthf_formatted_at_response, SD_BUS_VTABLE_UNPRIVILEGED),
  SD_BUS_METHOD("bthf_at_response", "iis", nullptr, bthf_at_response, SD_BUS_VTABLE_UNPRIVILEGED),
  SD_BUS_METHOD("bthf_clcc_response", "iiiiisis", nullptr, bthf_clcc_response, SD_BUS_VTABLE_UNPRIVILEGED),
  SD_BUS_METHOD("bthf_phone_state_change", "iiisis", nullptr, bthf_phone_state_change, SD_BUS_VTABLE_UNPRIVILEGED),
  SD_BUS_METHOD("bthf_cleanup", "", nullptr, bthf_cleanup, SD_BUS_VTABLE_UNPRIVILEGED),
  SD_BUS_METHOD("bthf_set_sco_allowed", "i", nullptr, bthf_set_sco_allowed, SD_BUS_VTABLE_UNPRIVILEGED),
  SD_BUS_METHOD("bthf_send_bsir", "is", nullptr, bthf_send_bsir, SD_BUS_VTABLE_UNPRIVILEGED),
  SD_BUS_METHOD("bthf_set_active_device", "s", nullptr, bthf_set_active_device, SD_BUS_VTABLE_UNPRIVILEGED),
  /*hf_ag_vendor*/
  SD_BUS_METHOD("bthf_init_vendor", "", nullptr, bthf_init_vendor, SD_BUS_VTABLE_UNPRIVILEGED),
  SD_BUS_METHOD("bthf_bind_response_vendor", "iis", nullptr, bthf_bind_response_vendor, SD_BUS_VTABLE_UNPRIVILEGED),
  SD_BUS_METHOD("bthf_bind_string_response_vendor", "ss", nullptr, bthf_bind_string_response_vendor, SD_BUS_VTABLE_UNPRIVILEGED),
  SD_BUS_METHOD("bthf_cleanup_vendor", "", nullptr, bthf_cleanup_vendor, SD_BUS_VTABLE_UNPRIVILEGED),
  SD_BUS_VTABLE_END};
  
  /* for receiver 
        g_sdbus instance is already initialized by calling open - it was done by btdaemon.
        no need to call sd_bus_open_system() for g_sdbus
  */
  int res;

  ALOGD(LOGTAG "::%s",__func__);

  if (g_sdbus == NULL) { ALOGE(LOGTAG "g_sdbus is NULL"); return false;}

  res = sd_bus_add_object_vtable(g_sdbus, NULL/*&m_sdbusSlot*/, DBUS_A_OBJ_PATH, DBUS_A_IF_NAME, dbus_vtable, NULL);
  if (res < 0) {
    ALOGE(LOGTAG "::interface init failed on path %s: %d - %s\n", DBUS_A_OBJ_PATH, -res, strerror(-res));
    return false;
  }

  ALOGD(LOGTAG "::%s %s is created", __func__, DBUS_A_IF_NAME);
  
  /* create an sd bus instance for caller */
  res = sd_bus_open_system(&g_sdbus_call);
  if( res < 0 )
  {
    ALOGE(LOGTAG "::%s D-Bus is not Initialised. res : %d - %s", __func__, -res, strerror(-res));
    return false;
  }

  if (sd_bus_request_name(g_sdbus_call, DBUS_A_SVC_NAME_SENDER, 0) < 0)
  {
    ALOGE(LOGTAG "::%s Failed to acquire name on user bus.", __func__);
    return false;
  }
  
  ALOGD(LOGTAG "::%s Successed to open sdbus to call a method for btappipc", __func__);

  /* init HAL*/
  if (bluetooth_interface != NULL)
  {
    sBtHfpAgInterface = (bthf_interface_t *)bluetooth_interface->get_profile_interface(BT_PROFILE_HANDSFREE_ID);
    if (sBtHfpAgInterface == NULL)
    {
      // TODO: sent message to indicate failure for profile init
      ALOGE(LOGTAG "::get profile interface failed, returning");
      return false;
    }
    sBtHfpAgVendorInterface = (bthf_vendor_interface_t *)bluetooth_interface->get_profile_interface(BT_PROFILE_HANDSFREE_VENDOR_ID);
    if (sBtHfpAgVendorInterface == NULL)
    {
      ALOGE(LOGTAG "::get profile vendor interface failed, returning");
      return false;
    }
  }
  return 0;
}

void hfpag_interface_a_deinit (void)
{
  /* deinit dbus and HAL */
  /* deinit HAL */	
  if(sBtHfpAgInterface != NULL) {
    ALOGD(LOGTAG "::%s cleaning BtHfpAgInerface", __func__);
    if (g_hfpag_initialized) {
      sBtHfpAgInterface->cleanup();
      g_hfpag_initialized = false;
    }
    sBtHfpAgInterface = NULL;
  }
  if(sBtHfpAgVendorInterface != NULL) {
    ALOGD(LOGTAG "::%s cleaning BtHfpAgVendorInterface", __func__);
    sBtHfpAgVendorInterface->cleanup_vendor();
    sBtHfpAgVendorInterface = NULL;
  }  
  
  /* deinit dbus */
  if (g_sdbus_call != nullptr)
  {
    ALOGD(LOGTAG "::%s cleaning sdbus_call", __func__);
    sd_bus_flush_close_unref(g_sdbus_call);
    g_sdbus_call = nullptr;
  }
}


