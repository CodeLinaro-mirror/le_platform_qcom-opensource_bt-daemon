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

#include <hardware/bt_gatt.h>
#include <hardware/bt_gatt_types.h>
#include <hardware/bluetooth.h>
#include <base/bind.h>
#include <iostream>
#include <algorithm>
#include <iterator>
#include <sstream>
#include <memory>
#include "Sdbus.hpp"
#include "GattNativeInterfaceV2_a.hpp"



#if 0 // defined(ALOGE)        // 
static int _priority = 4;
#define GATT_LOG(_priority, _fmt, ...)                              \
  do {                                                             \
    if (_priority <= 3) {                              \
      fprintf(stdout, "<%d>" _fmt "\n", _priority, ##__VA_ARGS__); \
    }                                                              \
  } while (0)

#define GATT_LOGE(_fmt,...) GATT_LOG(0,, _fmt, ##__VA_ARGS__);
#define GATT_LOGW(_fmt,...) GATT_LOG(1,, _fmt, ##__VA_ARGS__);
#define GATT_LOGI(_fmt,...) GATT_LOG(2,, _fmt, ##__VA_ARGS__);
#define GATT_LOGD(_fmt,...) GATT_LOG(3,, _fmt, ##__VA_ARGS__);
#else                     // log output path : stdout or jounald
#define GATT_LOGE ADK_LOG_ERROR
#define GATT_LOGW ADK_LOG_WARNING
#define GATT_LOGI ADK_LOG_INFO
#define GATT_LOGD ADK_LOG_DEBUG
#endif

namespace gatt {

#define LOG_TAG "btdaemon_gatt"         // Logcat TAG
#define LOGTAG "GattNativeInterfaceV2a" // Log prefix

#define LOG_NDEBUG 0

#define DBUS_SVC_NAME   "com.qualcomm.qti.adk.btipc.daemon"
#define DBUS_IF_NAME    "com.qualcomm.qti.adk.btipc.daemon.gatt"
#define DBUS_OBJ_PATH   "/com/qualcomm/qti/adk/btipc/daemon/gatt"  // Object path of D-Bus interface

#define DBUS_SVC_NAME_SENDER  "com.qualcomm.qti.adk.btipc.daemon.sender"

#define GATT_BTAPP_SERVICE    "com.qualcomm.qti.adk.btipc.app"            /* service to contact */
#define GATT_BTAPP_INTERFACE  "com.qualcomm.qti.adk.btipc.app.gatt"       /* interface name */
#define GATT_BTAPP_OBJ_PATH   "/com/qualcomm/qti/adk/btipc/app/gatt"      /* object path */

#define CHECK_GATT_IF(msg)                                        \
  if (!sGattIf) {                                                 \
    GATT_LOGE(LOGTAG "::%s : Gatt Interface is NULL.", __func__); \
    return sd_bus_reply_method_return(msg, nullptr);              \
  }
  
#define WRITE_SDBUS_ARRAY_FROM_VECTOR( m, datatype, sdbus_type, vect_name )  {                    \
  int res;                                                                                        \
  res = sd_bus_message_open_container(m, SD_BUS_TYPE_ARRAY, TYPE_TO_STR(sdbus_type));             \
  if( res < 0 ) {                                                                                 \
    GATT_LOGE(LOGTAG "::%s Failed to open containner: %d - %s", __func__, -res, strerror(-res));  \
    goto finish;                                                                                  \
  }                                                                                               \
  \
  for(const auto it : vect_name)  {                                                               \
      res = sd_bus_message_append_basic(m, sdbus_type, &it);                                      \
      if( res < 0 ) break;                                                                        \
  }                                                                                               \
  sd_bus_message_close_container(m);                                                              \
}

#define READ_SDBUS_ARRAY_TO_VECTOR( m, datatype, sdbus_type, vect_name )  {                       \
  int res;                                                                                        \
  res = sd_bus_message_enter_container(m, SD_BUS_TYPE_ARRAY, TYPE_TO_STR(sdbus_type));            \
  if( res < 0 ) {                                                                                 \
    GATT_LOGE(LOGTAG "::%s Failed to enter containner: %d - %s", __func__, -res, strerror(-res)); \
    return sd_bus_reply_method_return(m, nullptr);                                                \
  }                                                                                               \
  \
  for(;;) {                                                                                       \
      datatype vect;                                                                              \
      \      
      res = sd_bus_message_read_basic(m, sdbus_type, &vect);                                      \
      if( 0 == res || res < 0 ) break;                                                            \
      vect_name.push_back(vect);                                                                  \
  }                                                                                               \
  sd_bus_message_exit_container(m);                                                               \
}

#define CHECK_DBUS_CALL_RESULT( rtn, m )  {                                                       \
  GATT_LOGD(LOGTAG "(%s) call finished!!", __func__);                                             \
  if( rtn < 0 ) {                                                                                 \
    GATT_LOGE(LOGTAG "(%s) Failed to call method : %d - %s", __func__, -rtn, strerror(-rtn));     \
  }                                                                                               \
  if( m != NULL )   sd_bus_message_unref(m);                                                      \
}

static RawAddress str2addr(string address) {
  RawAddress bd_addr;

  RawAddress::FromString(std::string(address), bd_addr);

  return bd_addr;
}

static string* addr2Str(RawAddress address) {
  return new string(address.ToString());
}

static btapp::Uuid bluetoothUuid2btAppUuid(bluetooth::Uuid uuid) {
  return btapp::Uuid::From128BitBE(uuid.To128BitBE());
}

static bluetooth::Uuid btAppUuid2bluetoothUuid(btapp::Uuid uuid) {
  return bluetooth::Uuid::From128BitBE(uuid.To128BitBE());
}

/**
 * BTA client callbacks
 */

static sd_bus *g_sdbus_call = nullptr;

static bool open_sdbus_call()  {
  int rtn;

  rtn = sd_bus_open_system(&g_sdbus_call);
  if( rtn < 0 )
  {
    GATT_LOGE(LOGTAG "::%s D-Bus is not Initialised. rtn : %d - %s", __func__, -rtn, strerror(-rtn));
    return false;
  }

  if (sd_bus_request_name(g_sdbus_call, DBUS_SVC_NAME_SENDER, 0) < 0)
  {
    GATT_LOGE(LOGTAG "::%s Failed to acquire name on user bus.", __func__);
    return false;
  }

  GATT_LOGD(LOGTAG "::%s Successed to open sdbus to call a method for btappipc", __func__);

  return true;
}

static void close_sdbus_call() {
  if (g_sdbus_call != nullptr)
  {
    sd_bus_flush_close_unref(g_sdbus_call);
    g_sdbus_call = nullptr;
  }
}

static void btgattc_register_app_cb(int status, int clientIf, const bluetooth::Uuid& app_uuid) {
    GATT_LOGD(LOGTAG " (%s) status = %d, clientIf = %d, app_uuid = %s",
      __func__, status, clientIf, app_uuid.ToString().c_str());

  int rtn;
  sd_bus_message *m = NULL;

  rtn = sd_bus_call_method(g_sdbus_call,
             GATT_BTAPP_SERVICE,            /* service to contact */
             GATT_BTAPP_OBJ_PATH,           /* object path */
             GATT_BTAPP_INTERFACE,          /* interface name */
             __func__,                      /* method name */
             NULL,                          /* object to return error in */
             &m,                            /* return message on success */
             "iis",                         /* input signature */
             status,                        /* parameters */
             clientIf,
             app_uuid.ToString().c_str() );             
  
  CHECK_DBUS_CALL_RESULT( rtn, m );
}

static void btgattc_open_cb(int conn_id, int status, int clientIf,
                     const RawAddress& bda) {
  GATT_LOGD(LOGTAG "(%s) conn_id: %d status: %d client_if: %d",
    __func__, conn_id, status, clientIf);

  int rtn;
  sd_bus_message *m = NULL;

  rtn = sd_bus_call_method(g_sdbus_call,
             GATT_BTAPP_SERVICE,            /* service to contact */
             GATT_BTAPP_OBJ_PATH,           /* object path */
             GATT_BTAPP_INTERFACE,          /* interface name */
             __func__,                      /* method name */
             NULL,                          /* object to return error in */
             &m,                            /* return message on success */
             "iiis",                        /* input signature */
             conn_id,                       /* parameters */
             status,
             clientIf,
             bda.ToString().c_str() );             
  
  CHECK_DBUS_CALL_RESULT( rtn, m );

}

static void btgattc_close_cb(int conn_id, int status, int clientIf,
                      const RawAddress& bda) {
  GATT_LOGD(LOGTAG "(%s) conn_id: %d status: %d client_if: %d",
      __func__, conn_id, status, clientIf);

  int rtn;
  sd_bus_message *m = NULL;

  rtn = sd_bus_call_method(g_sdbus_call,
             GATT_BTAPP_SERVICE,            /* service to contact */
             GATT_BTAPP_OBJ_PATH,           /* object path */
             GATT_BTAPP_INTERFACE,          /* interface name */
             __func__,                      /* method name */
             NULL,                          /* object to return error in */
             &m,                            /* return message on success */
             "iiis",                        /* input signature */
             conn_id,                       /* parameters */
             status,
             clientIf,
             bda.ToString().c_str() );             
  
  CHECK_DBUS_CALL_RESULT( rtn, m );
}

static void btgattc_search_complete_cb(int conn_id, int status) {
  GATT_LOGD(LOGTAG "(%s) status: %d conn_id: %d",__func__,status, conn_id);

  int rtn;
  sd_bus_message *m = NULL;

  rtn = sd_bus_call_method(g_sdbus_call,
             GATT_BTAPP_SERVICE,            /* service to contact */
             GATT_BTAPP_OBJ_PATH,           /* object path */
             GATT_BTAPP_INTERFACE,          /* interface name */
             __func__,                      /* method name */
             NULL,                          /* object to return error in */
             &m,                            /* return message on success */
             "ii",                          /* input signature */
             conn_id,                       /* parameters */
             status);
  
  CHECK_DBUS_CALL_RESULT( rtn, m );

}

static void btgattc_register_for_notification_cb(int conn_id, int registered,
                                          int status, uint16_t handle) {
  GATT_LOGD(LOGTAG "(%s) conn_id: %d status: %d registered: %d, handle: %d",
      __func__, conn_id, status, registered, handle);

  int rtn;
  sd_bus_message *m = NULL;

  rtn = sd_bus_call_method(g_sdbus_call,
             GATT_BTAPP_SERVICE,            /* service to contact */
             GATT_BTAPP_OBJ_PATH,           /* object path */
             GATT_BTAPP_INTERFACE,          /* interface name */
             __func__,                      /* method name */
             NULL,                          /* object to return error in */
             &m,                            /* return message on success */
             "iiiq",                          /* input signature */
             conn_id,                       /* parameters */
             registered,
             status,
             handle);
  
  CHECK_DBUS_CALL_RESULT( rtn, m );
}

static void btgattc_notify_cb(int conn_id, const btgatt_notify_params_t& p_data) {

  GATT_LOGD(LOGTAG "(%s) conn_id : %d",__func__,conn_id);

  /* signature : iaysqqy  */

  int rtn;
  sd_bus_message *m = NULL;

  rtn = sd_bus_message_new_method_call( g_sdbus_call,
                                        &m,
                                        GATT_BTAPP_SERVICE,            /* service to contact */
                                        GATT_BTAPP_OBJ_PATH,           /* object path */
                                        GATT_BTAPP_INTERFACE,          /* interface name */
                                        __func__);                     /* method name */
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "(%s) Failed to create new method call : %d - %s", __func__, -rtn, strerror(-rtn)); \
    goto finish;
  }

  rtn = sd_bus_message_append(m, "i", conn_id);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "(%s) Failed to append data: %d - %s", __func__, -rtn, strerror(-rtn)); \
    goto finish;
  }

  rtn = sd_bus_message_append_array( m, 'y', (const void *)p_data.value, BTGATT_MAX_ATTR_LEN);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "(%s) Failed to append array: %d - %s", __func__, -rtn, strerror(-rtn)); \
    goto finish;
  }

  rtn = sd_bus_message_append(m, "sqqy", p_data.bda.ToString().c_str(), p_data.handle, p_data.len, p_data.is_notify);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "(%s) Failed to append data: %d - %s", __func__, -rtn, strerror(-rtn)); \
    goto finish;
  }

  rtn = sd_bus_call(g_sdbus_call, m, -1, nullptr, nullptr);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "(%s) Failed to call: %d - %s", __func__, -rtn, strerror(-rtn)); \
  }

finish:
  if( m != NULL ) sd_bus_message_unref(m);
  return ;
}

static void btgattc_read_characteristic_cb(int conn_id, int status,
                                    btgatt_read_params_t* p_data) {
  GATT_LOGD(LOGTAG "(%s) status: %d conn_id: %d",__func__,status, conn_id);

  /* signature : iiqayqqy  */

  int rtn;
  sd_bus_message *m = NULL;

  rtn = sd_bus_message_new_method_call( g_sdbus_call,
                                        &m,
                                        GATT_BTAPP_SERVICE,            /* service to contact */
                                        GATT_BTAPP_OBJ_PATH,           /* object path */
                                        GATT_BTAPP_INTERFACE,          /* interface name */
                                        __func__);                     /* method name */
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "(%s) Failed to create new method call : %d - %s", __func__, -rtn, strerror(-rtn)); \
    goto finish;
  }

  rtn = sd_bus_message_append(m, "iiq", conn_id, status, p_data->handle);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "(%s) Failed to append data: %d - %s", __func__, -rtn, strerror(-rtn)); \
    goto finish;
  }

  rtn = sd_bus_message_append_array( m, 'y', (const void *)p_data->value.value, BTGATT_MAX_ATTR_LEN);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "(%s) Failed to append array: %d - %s", __func__, -rtn, strerror(-rtn)); \
    goto finish;
  }

  rtn = sd_bus_message_append(m, "qqy", p_data->value.len, p_data->value_type, p_data->status);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "(%s) Failed to append data: %d - %s", __func__, -rtn, strerror(-rtn)); \
    goto finish;
  }

  rtn = sd_bus_call(g_sdbus_call, m, -1, nullptr, nullptr);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "(%s) Failed to call: %d - %s", __func__, -rtn, strerror(-rtn)); 
  }

finish:
  if( m != NULL ) sd_bus_message_unref(m);
  return ;

}

static void btgattc_write_characteristic_cb(int conn_id, int status, uint16_t handle) {
  GATT_LOGD(LOGTAG "(%s) status : %d conn_id : %d, handle: %d",__func__,status, conn_id, handle);

  int rtn;
  sd_bus_message *m = NULL;

  rtn = sd_bus_call_method(g_sdbus_call,
             GATT_BTAPP_SERVICE,            /* service to contact */
             GATT_BTAPP_OBJ_PATH,           /* object path */
             GATT_BTAPP_INTERFACE,          /* interface name */
             __func__,                      /* method name */
             NULL,                          /* object to return error in */
             &m,                            /* return message on success */
             "iiq",                          /* input signature */
             conn_id,                       /* parameters */
             status,
             handle);
  
  CHECK_DBUS_CALL_RESULT( rtn, m );
}

static void btgattc_execute_write_cb(int conn_id, int status) {
  GATT_LOGD(LOGTAG "(%s) status : %d conn_id : %d",__func__,status, conn_id);

  int rtn;
  sd_bus_message *m = NULL;

  rtn = sd_bus_call_method(g_sdbus_call,
             GATT_BTAPP_SERVICE,            /* service to contact */
             GATT_BTAPP_OBJ_PATH,           /* object path */
             GATT_BTAPP_INTERFACE,          /* interface name */
             __func__,                      /* method name */
             NULL,                          /* object to return error in */
             &m,                            /* return message on success */
             "ii",                          /* input signature */
             conn_id,                       /* parameters */
             status);
  
  CHECK_DBUS_CALL_RESULT( rtn, m );
}

static void btgattc_read_descriptor_cb(int conn_id, int status,
                                const btgatt_read_params_t& p_data) {
  GATT_LOGD(LOGTAG "(%s) status : %d conn_id : %d",__func__, status, conn_id);

  /* signature : iiqayqqy  */

  int rtn;
  sd_bus_message *m = NULL;

  rtn = sd_bus_message_new_method_call( g_sdbus_call,
                                        &m,
                                        GATT_BTAPP_SERVICE,            /* service to contact */
                                        GATT_BTAPP_OBJ_PATH,           /* object path */
                                        GATT_BTAPP_INTERFACE,          /* interface name */
                                        __func__);                     /* method name */
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "(%s) Failed to create new method call : %d - %s", __func__, -rtn, strerror(-rtn)); 
    goto finish;
  }

  rtn = sd_bus_message_append(m, "iiq", conn_id, status, p_data.handle);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "(%s) Failed to append data: %d - %s", __func__, -rtn, strerror(-rtn)); 
    goto finish;
  }

  rtn = sd_bus_message_append_array( m, 'y', (const void *)p_data.value.value, BTGATT_MAX_ATTR_LEN);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "(%s) Failed to append array: %d - %s", __func__, -rtn, strerror(-rtn)); 
    goto finish;
  }

  rtn = sd_bus_message_append(m, "qqy", p_data.value.len, p_data.value_type, p_data.status);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "(%s) Failed to append data: %d - %s", __func__, -rtn, strerror(-rtn)); 
    goto finish;
  }

  rtn = sd_bus_call(g_sdbus_call, m, -1, nullptr, nullptr);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "(%s) Failed to call: %d - %s", __func__, -rtn, strerror(-rtn)); 
  }

finish:
  if( m != NULL ) sd_bus_message_unref(m);
  return ;
}

static void btgattc_write_descriptor_cb(int conn_id, int status, uint16_t handle) {
  GATT_LOGD(LOGTAG "(%s) status : %d conn_id : %d, handle: %d",__func__,status, conn_id, handle);

  int rtn;
  sd_bus_message *m = NULL;

  rtn = sd_bus_call_method(g_sdbus_call,
             GATT_BTAPP_SERVICE,            /* service to contact */
             GATT_BTAPP_OBJ_PATH,           /* object path */
             GATT_BTAPP_INTERFACE,          /* interface name */
             __func__,                      /* method name */
             NULL,                          /* object to return error in */
             &m,                            /* return message on success */
             "iiq",                         /* input signature */
             conn_id,                       /* parameters */
             status,
             handle);
  
  CHECK_DBUS_CALL_RESULT( rtn, m );

}

static void btgattc_remote_rssi_cb(int client_if, const RawAddress& bda, int rssi,
                            int status) {
  GATT_LOGD(LOGTAG "(%s) status : %d client_if : %d, rssi: %d",
    __func__,status, client_if, rssi);

  int rtn;
  sd_bus_message *m = NULL;

  rtn = sd_bus_call_method(g_sdbus_call,
             GATT_BTAPP_SERVICE,            /* service to contact */
             GATT_BTAPP_OBJ_PATH,           /* object path */
             GATT_BTAPP_INTERFACE,          /* interface name */
             __func__,                      /* method name */
             NULL,                          /* object to return error in */
             &m,                            /* return message on success */
             "isii",                        /* input signature */
             client_if,                     /* parameters */
             bda.ToString().c_str(),
             rssi,
             status);
  
  CHECK_DBUS_CALL_RESULT( rtn, m );
}

static void btgattc_configure_mtu_cb(int conn_id, int status, int mtu) {
  GATT_LOGD(LOGTAG "(%s) status : %d conn_id : %d, mtu: %d",
    __func__, status, conn_id, mtu);

  int rtn;
  sd_bus_message *m = NULL;

  rtn = sd_bus_call_method(g_sdbus_call,
             GATT_BTAPP_SERVICE,            /* service to contact */
             GATT_BTAPP_OBJ_PATH,           /* object path */
             GATT_BTAPP_INTERFACE,          /* interface name */
             __func__,                      /* method name */
             NULL,                          /* object to return error in */
             &m,                            /* return message on success */
             "iii",                         /* input signature */
             conn_id,                       /* parameters */
             status,
             mtu);
  
  CHECK_DBUS_CALL_RESULT( rtn, m );
}

static void btgattc_congestion_cb(int conn_id, bool congested) {
  GATT_LOGD(LOGTAG "(%s) conn_id : %d congested : %d",__func__, conn_id, congested);

  int rtn;
  sd_bus_message *m = NULL;

  rtn = sd_bus_call_method(g_sdbus_call,
             GATT_BTAPP_SERVICE,            /* service to contact */
             GATT_BTAPP_OBJ_PATH,           /* object path */
             GATT_BTAPP_INTERFACE,          /* interface name */
             __func__,                      /* method name */
             NULL,                          /* object to return error in */
             &m,                            /* return message on success */
             "ii",                          /* input signature */
             conn_id,                       /* parameters */
             (int)congested);
  
  CHECK_DBUS_CALL_RESULT( rtn, m );
}

static void btgattc_get_gatt_db_cb(int conn_id, const btgatt_db_element_t* db,
                            int count) {
  GATT_LOGD(LOGTAG "(%s) conn_id: %d, count: %d",__func__,conn_id, count);

  /* signature : iia(qsiqqqyq)  */

  int rtn;
  sd_bus_message *m = NULL;

  rtn = sd_bus_message_new_method_call( g_sdbus_call,
                                        &m,
                                        GATT_BTAPP_SERVICE,            /* service to contact */
                                        GATT_BTAPP_OBJ_PATH,           /* object path */
                                        GATT_BTAPP_INTERFACE,          /* interface name */
                                        __func__);                     /* method name */
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "(%s) Failed to create new method call : %d - %s", __func__, -rtn, strerror(-rtn)); 
    goto finish;
  }

  rtn = sd_bus_message_append(m, "ii", conn_id, count);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "(%s) Failed to append data: %d - %s", __func__, -rtn, strerror(-rtn)); 
    goto finish;
  }

  rtn = sd_bus_message_open_container(m, SD_BUS_TYPE_ARRAY, "(qsiqqqyq)");
  if( rtn < 0 ) { 
    GATT_LOGE(LOGTAG "::%s Failed to open containner: %d - %s", __func__, -rtn, strerror(-rtn));
    goto finish;
  } 

  for(int i=0; i<count; i++)  { 
    btgatt_db_element_t *element = (btgatt_db_element_t *)&db[i];

    rtn = sd_bus_message_open_container(m, 'r', "qsiqqqyq");
    if( rtn < 0 ) {
      GATT_LOGE(LOGTAG "(%s) Failed to open container2: %d - %s", __func__, -rtn, strerror(-rtn)); 
      goto finish;
    }

    rtn = sd_bus_message_append(m, "qsiqqqyq",  element->id,
                                                element->uuid.ToString().c_str(),
                                                (int)element->type,
                                                element->attribute_handle,
                                                element->start_handle,
                                                element->end_handle,
                                                element->properties,
                                                element->permissions);
    if( rtn < 0 ) {
      GATT_LOGE(LOGTAG "(%s) Failed to append data: %d - %s", __func__, -rtn, strerror(-rtn)); 
      goto finish;
    }

    sd_bus_message_close_container(m);
    if( rtn < 0 ) {
      GATT_LOGE(LOGTAG "(%s) Failed to open container2: %d - %s", __func__, -rtn, strerror(-rtn)); 
      break;
    }
  }
  sd_bus_message_close_container(m);

  rtn = sd_bus_call(g_sdbus_call, m, -1, nullptr, nullptr);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "(%s) Failed to call: %d - %s", __func__, -rtn, strerror(-rtn)); 
  }

finish:
  if( m != NULL ) sd_bus_message_unref(m);
  return ;
}

static void btgattc_phy_updated_cb(int conn_id, uint8_t tx_phy, uint8_t rx_phy,
                            uint8_t status) {
  GATT_LOGD(LOGTAG "(%s) conn_id: %d tx_phy: %d, rx_phy: %d, status: %d",
      __func__,conn_id, tx_phy, rx_phy, status);

  int rtn;
  sd_bus_message *m = NULL;

  rtn = sd_bus_call_method(g_sdbus_call,
             GATT_BTAPP_SERVICE,            /* service to contact */
             GATT_BTAPP_OBJ_PATH,           /* object path */
             GATT_BTAPP_INTERFACE,          /* interface name */
             __func__,                      /* method name */
             NULL,                          /* object to return error in */
             &m,                            /* return message on success */
             "iyyy",                        /* input signature */
             conn_id,                       /* parameters */
             tx_phy,
             rx_phy,
             status);
  
  CHECK_DBUS_CALL_RESULT( rtn, m );
}

static void btgattc_conn_updated_cb(int conn_id, uint16_t interval, uint16_t latency,
                             uint16_t timeout, uint8_t status) {
  GATT_LOGD(LOGTAG "(%s) conn_id: %d interval: %d, latency: %d, timeout: %d status: %d",
      __func__,conn_id, interval, latency, timeout, status);

  int rtn;
  sd_bus_message *m = NULL;

  rtn = sd_bus_call_method(g_sdbus_call,
             GATT_BTAPP_SERVICE,            /* service to contact */
             GATT_BTAPP_OBJ_PATH,           /* object path */
             GATT_BTAPP_INTERFACE,          /* interface name */
             __func__,                      /* method name */
             NULL,                          /* object to return error in */
             &m,                            /* return message on success */
             "iqqqy",                       /* input signature */
             conn_id,                       /* parameters */
             interval, 
             latency,
             timeout,
             status);
  
  CHECK_DBUS_CALL_RESULT( rtn, m );
}

static void readClientPhyCb(uint8_t clientIf, RawAddress bda, uint8_t tx_phy,
                            uint8_t rx_phy, uint8_t status) {
  GATT_LOGD(LOGTAG "(%s) clientIf: %d, bda: %s, tx_phy: %d, rx_phy: %d, status: %d",
      __func__,clientIf,  bda.ToString().c_str(), tx_phy, rx_phy, status);

  int rtn;
  sd_bus_message *m = NULL;

  rtn = sd_bus_call_method(g_sdbus_call,
             GATT_BTAPP_SERVICE,            /* service to contact */
             GATT_BTAPP_OBJ_PATH,           /* object path */
             GATT_BTAPP_INTERFACE,          /* interface name */
             __func__,                      /* method name */
             NULL,                          /* object to return error in */
             &m,                            /* return message on success */
             "ysyyy",                       /* input signature */
             clientIf,                      /* parameters */
             bda.ToString().c_str(),
             tx_phy,
             rx_phy,
             status);
  
  CHECK_DBUS_CALL_RESULT( rtn, m );
}


/**
 * BTA server callbacks
 */

static void btgatts_register_app_cb(int status, int server_if, const bluetooth::Uuid& uuid) {
  GATT_LOGD(LOGTAG "(%s) server_if: %d status: %d", __func__,server_if, status);

  int rtn;
  sd_bus_message *m = NULL;

  rtn = sd_bus_call_method(g_sdbus_call,
             GATT_BTAPP_SERVICE,            /* service to contact */
             GATT_BTAPP_OBJ_PATH,           /* object path */
             GATT_BTAPP_INTERFACE,          /* interface name */
             __func__,                      /* method name */
             NULL,                          /* object to return error in */
             &m,                            /* return message on success */
             "iis",                         /* input signature */
             status,                        /* parameters */
             server_if,
             uuid.ToString().c_str() );             

  CHECK_DBUS_CALL_RESULT( rtn, m );
}

static void btgatts_connection_cb(int conn_id, int server_if, int connected,
                           const RawAddress& bda) {
  GATT_LOGD(LOGTAG "(%s) connid : %d server_if : %d status : %d bda (%s)",__func__, conn_id,
      server_if, connected, bda.ToString().c_str());

  int rtn;
  sd_bus_message *m = NULL;

  rtn = sd_bus_call_method(g_sdbus_call,
             GATT_BTAPP_SERVICE,            /* service to contact */
             GATT_BTAPP_OBJ_PATH,           /* object path */
             GATT_BTAPP_INTERFACE,          /* interface name */
             __func__,                      /* method name */
             NULL,                          /* object to return error in */
             &m,                            /* return message on success */
             "iiis",                        /* input signature */
             conn_id,                       /* parameters */
             server_if,
             connected,
             bda.ToString().c_str());
  
  CHECK_DBUS_CALL_RESULT( rtn, m );

}

static void btgatts_service_added_cb(int status, int server_if,
                              std::vector<btgatt_db_element_t> service) {
  GATT_LOGD(LOGTAG "(%s) status : %d server_if : %d vector size:%d",__func__, status, server_if, service.size());

  /* signature : iia(qsiqqqyq) */

  int rtn;
  sd_bus_message *m = NULL;

  rtn = sd_bus_message_new_method_call( g_sdbus_call,
                                        &m,
                                        GATT_BTAPP_SERVICE,            /* service to contact */
                                        GATT_BTAPP_OBJ_PATH,           /* object path */
                                        GATT_BTAPP_INTERFACE,          /* interface name */
                                        __func__);                     /* method name */
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "(%s) Failed to create new method call : %d - %s", __func__, -rtn, strerror(-rtn)); 
    goto finish;
  }

  rtn = sd_bus_message_append(m, "ii", status, server_if);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "(%s) Failed to append data: %d - %s", __func__, -rtn, strerror(-rtn)); 
    goto finish;
  }

  rtn = sd_bus_message_open_container(m, SD_BUS_TYPE_ARRAY, "(qsiqqqyq)");
  if( rtn < 0 ) { 
    GATT_LOGE(LOGTAG "::%s Failed to open containner: %d - %s", __func__, -rtn, strerror(-rtn));
    goto finish;
  } 

  for(const auto it : service)  { 
    rtn = sd_bus_message_open_container(m, 'r', "qsiqqqyq");
    if( rtn < 0 ) {
      GATT_LOGE(LOGTAG "(%s) Failed to open container2: %d - %s", __func__, -rtn, strerror(-rtn)); 
      goto finish;
    }

    rtn = sd_bus_message_append(m, "qsiqqqyq",  it.id,
                                                it.uuid.ToString().c_str(),
                                                (int)it.type,
                                                it.attribute_handle,
                                                it.start_handle,
                                                it.end_handle,
                                                it.properties,
                                                it.permissions);
    sd_bus_message_close_container(m);
    if( rtn < 0 ) {
      GATT_LOGE(LOGTAG "(%s) Failed to open container2: %d - %s", __func__, -rtn, strerror(-rtn)); 
      break;
    }
  }
  sd_bus_message_close_container(m);

  rtn = sd_bus_call(g_sdbus_call, m, -1, nullptr, nullptr);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "(%s) Failed to call: %d - %s", __func__, -rtn, strerror(-rtn)); 
  }

finish:
  if( m != NULL ) sd_bus_message_unref(m);
  return ;
}

static void btgatts_service_stopped_cb(int status, int server_if, int srvc_handle) {
  GATT_LOGD(LOGTAG "(%s) status:: %d, server_if: %d, srvc_handle: %d",
      __func__, status, server_if, srvc_handle);

  int rtn;
  sd_bus_message *m = NULL;

  rtn = sd_bus_call_method(g_sdbus_call,
             GATT_BTAPP_SERVICE,            /* service to contact */
             GATT_BTAPP_OBJ_PATH,           /* object path */
             GATT_BTAPP_INTERFACE,          /* interface name */
             __func__,                      /* method name */
             NULL,                          /* object to return error in */
             &m,                            /* return message on success */
             "iii",                         /* input signature */
             status,                        /* parameters */
             server_if,
             srvc_handle);
  
  CHECK_DBUS_CALL_RESULT( rtn, m );
}

static void  btgatts_service_deleted_cb(int status, int server_if, int srvc_handle) {
  GATT_LOGD(LOGTAG "(%s) status:: %d, server_if: %d, srvc_handle: %d",
      __func__, status, server_if, srvc_handle);

  int rtn;
  sd_bus_message *m = NULL;

  rtn = sd_bus_call_method(g_sdbus_call,
             GATT_BTAPP_SERVICE,            /* service to contact */
             GATT_BTAPP_OBJ_PATH,           /* object path */
             GATT_BTAPP_INTERFACE,          /* interface name */
             __func__,                      /* method name */
             NULL,                          /* object to return error in */
             &m,                            /* return message on success */
             "iii",                         /* input signature */
             status,                        /* parameters */
             server_if,
             srvc_handle);
  
  CHECK_DBUS_CALL_RESULT( rtn, m );
}

static void btgatts_request_read_characteristic_cb(int conn_id, int trans_id,
                                            const RawAddress& bda,
                                            int attr_handle, int offset,
                                            bool is_long) {
  GATT_LOGD(LOGTAG "(%s) connid: %d trans_id: %d, bda: %s, attr_handle: %d, offset:%d is_long: %d",
      __func__, conn_id, trans_id, bda.ToString().c_str(), attr_handle, offset, is_long);

  int rtn;
  sd_bus_message *m = NULL;

  rtn = sd_bus_call_method(g_sdbus_call,
             GATT_BTAPP_SERVICE,            /* service to contact */
             GATT_BTAPP_OBJ_PATH,           /* object path */
             GATT_BTAPP_INTERFACE,          /* interface name */
             __func__,                      /* method name */
             NULL,                          /* object to return error in */
             &m,                            /* return message on success */
             "iisiii",                      /* input signature */
             conn_id,                       /* parameters */
             trans_id,
             bda.ToString().c_str(),
             attr_handle,
             offset,
             (int)is_long);
  
  CHECK_DBUS_CALL_RESULT( rtn, m );
}

static void btgatts_request_read_descriptor_cb(int conn_id, int trans_id,
                                        const RawAddress& bda, int attr_handle,
                                        int offset, bool is_long) {
  GATT_LOGD(LOGTAG "(%s) connid: %d trans_id: %d, bda: %s, attr_handle: %d, offset:%d is_long: %d",
      __func__, conn_id, trans_id, bda.ToString().c_str(), attr_handle, offset, is_long);

  int rtn;
  sd_bus_message *m = NULL;

  rtn = sd_bus_call_method(g_sdbus_call,
             GATT_BTAPP_SERVICE,            /* service to contact */
             GATT_BTAPP_OBJ_PATH,           /* object path */
             GATT_BTAPP_INTERFACE,          /* interface name */
             __func__,                      /* method name */
             NULL,                          /* object to return error in */
             &m,                            /* return message on success */
             "iisiii",                      /* input signature */
             conn_id,                       /* parameters */
             trans_id,
             bda.ToString().c_str(),
             attr_handle,
             offset,
             (int)is_long);
  
  CHECK_DBUS_CALL_RESULT( rtn, m );
}

static void btgatts_request_write_characteristic_cb(int conn_id, int trans_id,
                                             const RawAddress& bda,
                                             int attr_handle, int offset,
                                             bool need_rsp, bool is_prep,
                                             std::vector<uint8_t> value) {
  GATT_LOGD(LOGTAG "(%s) connid: %d trans_id: %d, bda: %s, attr_handle: %d, offset:%d need_rsp: %d,"
      " is_prep:%d", __func__, conn_id, trans_id, bda.ToString().c_str(), attr_handle, offset,
      need_rsp, is_prep);

  int rtn;
  sd_bus_message *m = NULL;

  rtn = sd_bus_message_new_method_call( g_sdbus_call,
                                        &m,
                                        GATT_BTAPP_SERVICE,            /* service to contact */
                                        GATT_BTAPP_OBJ_PATH,           /* object path */
                                        GATT_BTAPP_INTERFACE,          /* interface name */
                                        __func__);                     /* method name */
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "(%s) Failed to create new method call : %d - %s", __func__, -rtn, strerror(-rtn)); 
    goto finish;
  }

  rtn = sd_bus_message_append(m, "iisiiii", conn_id, trans_id, bda.ToString().c_str(), attr_handle, offset, (int)need_rsp, (int)is_prep);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "(%s) Failed to append data: %d - %s", __func__, -rtn, strerror(-rtn)); 
    goto finish;
  }

  WRITE_SDBUS_ARRAY_FROM_VECTOR(m, uint8_t, SD_BUS_TYPE_BYTE, value);

  rtn = sd_bus_call(g_sdbus_call, m, -1, nullptr, nullptr);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "(%s) Failed to call: %d - %s", __func__, -rtn, strerror(-rtn)); 
  }

finish:
  if( m != NULL ) sd_bus_message_unref(m);
  return ;
}

static void btgatts_request_write_descriptor_cb(int conn_id, int trans_id,
                                         const RawAddress& bda, int attr_handle,
                                         int offset, bool need_rsp,
                                         bool is_prep,
                                         std::vector<uint8_t> value) {
  GATT_LOGD(LOGTAG "(%s) connid: %d trans_id: %d, bda: %s, attr_handle: %d, offset:%d need_rsp: %d,"
      " is_prep:%d", __func__, conn_id, trans_id, bda.ToString().c_str(), attr_handle, offset,
      need_rsp, is_prep);

  int rtn;
  sd_bus_message *m = NULL;

  rtn = sd_bus_message_new_method_call( g_sdbus_call,
                                        &m,
                                        GATT_BTAPP_SERVICE,            /* service to contact */
                                        GATT_BTAPP_OBJ_PATH,           /* object path */
                                        GATT_BTAPP_INTERFACE,          /* interface name */
                                        __func__);                     /* method name */
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "(%s) Failed to create new method call : %d - %s", __func__, -rtn, strerror(-rtn)); 
    goto finish;
  }

  rtn = sd_bus_message_append(m, "iisiiii", conn_id, trans_id, bda.ToString().c_str(), attr_handle, offset, (int)need_rsp, (int)is_prep);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "(%s) Failed to append data: %d - %s", __func__, -rtn, strerror(-rtn)); 
    goto finish;
  }

  WRITE_SDBUS_ARRAY_FROM_VECTOR(m, uint8_t, SD_BUS_TYPE_BYTE, value);

  rtn = sd_bus_call(g_sdbus_call, m, -1, nullptr, nullptr);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "(%s) Failed to call: %d - %s", __func__, -rtn, strerror(-rtn)); 
  }

finish:
  if( m != NULL ) sd_bus_message_unref(m);
  return ;

}

static void btgatts_request_exec_write_cb(int conn_id, int trans_id,
                                   const RawAddress& bda, int exec_write) {
  GATT_LOGD(LOGTAG "(%s) connid: %d trans_id: %d, bda: %s, exec_write: %d",
      __func__, conn_id, trans_id, bda.ToString().c_str(), exec_write);

  int rtn;
  sd_bus_message *m = NULL;

  rtn = sd_bus_call_method(g_sdbus_call,
             GATT_BTAPP_SERVICE,            /* service to contact */
             GATT_BTAPP_OBJ_PATH,           /* object path */
             GATT_BTAPP_INTERFACE,          /* interface name */
             __func__,                      /* method name */
             NULL,                          /* object to return error in */
             &m,                            /* return message on success */
             "iisi",                        /* input signature */
             conn_id,                       /* parameters */
             trans_id,
             bda.ToString().c_str(),
             exec_write);
  
  CHECK_DBUS_CALL_RESULT( rtn, m );
}

static void btgatts_response_confirmation_cb(int status, int handle) {
  GATT_LOGD(LOGTAG "(%s) status: %d handle: %d",__func__, status, handle);

  int rtn;
  sd_bus_message *m = NULL;

  rtn = sd_bus_call_method(g_sdbus_call,
             GATT_BTAPP_SERVICE,            /* service to contact */
             GATT_BTAPP_OBJ_PATH,           /* object path */
             GATT_BTAPP_INTERFACE,          /* interface name */
             __func__,                      /* method name */
             NULL,                          /* object to return error in */
             &m,                            /* return message on success */
             "ii",                          /* input signature */
             status,                        /* parameters */
             handle);
  
  CHECK_DBUS_CALL_RESULT( rtn, m );
}

static void btgatts_indication_sent_cb(int conn_id, int status) {
  GATT_LOGD(LOGTAG "(%s) conn_id : %d status:: %d",__func__, conn_id, status);

  int rtn;
  sd_bus_message *m = NULL;

  rtn = sd_bus_call_method(g_sdbus_call,
             GATT_BTAPP_SERVICE,            /* service to contact */
             GATT_BTAPP_OBJ_PATH,           /* object path */
             GATT_BTAPP_INTERFACE,          /* interface name */
             __func__,                      /* method name */
             NULL,                          /* object to return error in */
             &m,                            /* return message on success */
             "ii",                          /* input signature */
             conn_id,                       /* parameters */
             status);
  
  CHECK_DBUS_CALL_RESULT( rtn, m );
}

static void btgatts_congestion_cb(int conn_id, bool congested) {
  GATT_LOGD(LOGTAG "(%s) contested: %d conn_id: %d",__func__, congested, conn_id);

  int rtn;
  sd_bus_message *m = NULL;

  rtn = sd_bus_call_method(g_sdbus_call,
             GATT_BTAPP_SERVICE,            /* service to contact */
             GATT_BTAPP_OBJ_PATH,           /* object path */
             GATT_BTAPP_INTERFACE,          /* interface name */
             __func__,                      /* method name */
             NULL,                          /* object to return error in */
             &m,                            /* return message on success */
             "ii",                          /* input signature */
             conn_id,                       /* parameters */
             (int)congested);
  
  CHECK_DBUS_CALL_RESULT( rtn, m );
}

static void btgatts_mtu_changed_cb(int conn_id, int mtu) {
  GATT_LOGD(LOGTAG "(%s) conn_id: %d Mtu: %d",__func__, conn_id, mtu);

  int rtn;
  sd_bus_message *m = NULL;

  rtn = sd_bus_call_method(g_sdbus_call,
             GATT_BTAPP_SERVICE,            /* service to contact */
             GATT_BTAPP_OBJ_PATH,           /* object path */
             GATT_BTAPP_INTERFACE,          /* interface name */
             __func__,                      /* method name */
             NULL,                          /* object to return error in */
             &m,                            /* return message on success */
             "ii",                          /* input signature */
             conn_id,                       /* parameters */
             mtu);
  
  CHECK_DBUS_CALL_RESULT( rtn, m );
}

static void btgatts_phy_updated_cb(int conn_id, uint8_t tx_phy, uint8_t rx_phy,
                            uint8_t status) {
  GATT_LOGD(LOGTAG "(%s) conn_id: %d tx_phy: %d, rx_phy: %d, status: %d",
      __func__,conn_id, tx_phy, rx_phy, status);

  int rtn;
  sd_bus_message *m = NULL;

  rtn = sd_bus_call_method(g_sdbus_call,
             GATT_BTAPP_SERVICE,            /* service to contact */
             GATT_BTAPP_OBJ_PATH,           /* object path */
             GATT_BTAPP_INTERFACE,          /* interface name */
             __func__,                      /* method name */
             NULL,                          /* object to return error in */
             &m,                            /* return message on success */
             "iyyy",                        /* input signature */
             conn_id,                       /* parameters */
             tx_phy, 
             rx_phy,
             status);
  
  CHECK_DBUS_CALL_RESULT( rtn, m );
}

static void btgatts_conn_updated_cb(int conn_id, uint16_t interval, uint16_t latency,
                             uint16_t timeout, uint8_t status) {
  GATT_LOGD(LOGTAG "(%s) conn_id: %d interval: %d, latency: %d, timeout: %d status: %d",
      __func__,conn_id, interval, latency, timeout, status);

  int rtn;
  sd_bus_message *m = NULL;

  rtn = sd_bus_call_method(g_sdbus_call,
             GATT_BTAPP_SERVICE,            /* service to contact */
             GATT_BTAPP_OBJ_PATH,           /* object path */
             GATT_BTAPP_INTERFACE,          /* interface name */
             __func__,                      /* method name */
             NULL,                          /* object to return error in */
             &m,                            /* return message on success */
             "iqqqy",                       /* input signature */
             conn_id,                       /* parameters */
             interval, 
             latency,
             timeout,
             status);
  
  CHECK_DBUS_CALL_RESULT( rtn, m );
}

static void readServerPhyCb(uint8_t serverIf, RawAddress bda, uint8_t tx_phy,
                            uint8_t rx_phy, uint8_t status) {
  GATT_LOGD(LOGTAG "(%s) serverIf: %d, bda: %s, tx_phy: %d, rx_phy: %d, status: %d",
      __func__,serverIf,  bda.ToString().c_str(), tx_phy, rx_phy, status);

  int rtn;
  sd_bus_message *m = NULL;

  rtn = sd_bus_call_method(g_sdbus_call,
             GATT_BTAPP_SERVICE,            /* service to contact */
             GATT_BTAPP_OBJ_PATH,           /* object path */
             GATT_BTAPP_INTERFACE,          /* interface name */
             __func__,                      /* method name */
             NULL,                          /* object to return error in */
             &m,                            /* return message on success */
             "ysyyy",                       /* input signature */
             serverIf,                      /* parameters */
             bda.ToString().c_str(),
             tx_phy,
             rx_phy,
             status);
  
  CHECK_DBUS_CALL_RESULT( rtn, m );
}

//scanner callbacks
static void register_scanner_cb(const bluetooth::Uuid& app_uuid, uint8_t scannerId,
                                 uint8_t status) {
  GATT_LOGD(LOGTAG "(%s) scannerId: %d status: %d",__func__, scannerId, status);

  int rtn;
  sd_bus_message *m = NULL;

  rtn = sd_bus_call_method(g_sdbus_call,
             GATT_BTAPP_SERVICE,            /* service to contact */
             GATT_BTAPP_OBJ_PATH,           /* object path */
             GATT_BTAPP_INTERFACE,          /* interface name */
             __func__,                      /* method name */
             NULL,                          /* object to return error in */
             &m,                            /* return message on success */
             "syy",                         /* input signature */
             app_uuid.ToString().c_str(),   /* parameters */
             scannerId,
             status);

  CHECK_DBUS_CALL_RESULT( rtn, m );
}

static void scan_params_cmpl_cb(uint8_t client_if, uint8_t status) {
  GATT_LOGD(LOGTAG "(%s) client_if: %d status: %d",__func__, client_if, status);

  int rtn;
  sd_bus_message *m = NULL;

  rtn = sd_bus_call_method(g_sdbus_call,
             GATT_BTAPP_SERVICE,            /* service to contact */
             GATT_BTAPP_OBJ_PATH,           /* object path */
             GATT_BTAPP_INTERFACE,          /* interface name */
             __func__,                      /* method name */
             NULL,                          /* object to return error in */
             &m,                            /* return message on success */
             "yy",                          /* input signature */
             client_if,
             status);

  CHECK_DBUS_CALL_RESULT( rtn, m );
}

static void scan_result_cb(uint16_t event_type, uint8_t addr_type,
                            RawAddress* bda, uint8_t primary_phy,
                            uint8_t secondary_phy, uint8_t advertising_sid,
                            int8_t tx_power, int8_t rssi,
                            uint16_t periodic_adv_int,
                            std::vector<uint8_t> adv_data) {

  GATT_LOGD(LOGTAG "(%s) event_type:%d, addr_type: %d, bda: %s, primary_phy: %d, "
      "secondary_phy: %d, advertising_sid: %d, tx_power: %d, rssi: %d, periodic_adv_int:%d"
      ,__func__, event_type, addr_type, (*bda).ToString().c_str(), primary_phy,
      secondary_phy, advertising_sid, tx_power, rssi, periodic_adv_int);

  int rtn;
  sd_bus_message *m = NULL;

  rtn = sd_bus_message_new_method_call( g_sdbus_call,
                                        &m,
                                        GATT_BTAPP_SERVICE,            /* service to contact */
                                        GATT_BTAPP_OBJ_PATH,           /* object path */
                                        GATT_BTAPP_INTERFACE,          /* interface name */
                                        __func__);                     /* method name */
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "(%s) Failed to create new method call : %d - %s", __func__, -rtn, strerror(-rtn)); 
    goto finish;
  }

  rtn = sd_bus_message_append(m, "qysyyyiiq", event_type, addr_type, (*bda).ToString().c_str(), primary_phy,
                                              secondary_phy, advertising_sid, (int)tx_power, (int)rssi, periodic_adv_int);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "(%s) Failed to append data: %d - %s", __func__, -rtn, strerror(-rtn)); 
    goto finish;
  }

  WRITE_SDBUS_ARRAY_FROM_VECTOR(m, uint8_t, SD_BUS_TYPE_BYTE, adv_data);

  rtn = sd_bus_call(g_sdbus_call, m, -1, nullptr, nullptr);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "(%s) Failed to call: %d - %s", __func__, -rtn, strerror(-rtn)); 
  }

finish:
  if( m != NULL ) sd_bus_message_unref(m);
  return ;
}

static void batchscan_reports_cb(int client_if, int status, int report_format,
                                  int num_records, std::vector<uint8_t> data) {
  GATT_LOGD(LOGTAG "(%s) status : %d client_if : %d",__func__,status, client_if);

  int rtn;
  sd_bus_message *m = NULL;

  rtn = sd_bus_message_new_method_call( g_sdbus_call,
                                        &m,
                                        GATT_BTAPP_SERVICE,            /* service to contact */
                                        GATT_BTAPP_OBJ_PATH,           /* object path */
                                        GATT_BTAPP_INTERFACE,          /* interface name */
                                        __func__);                     /* method name */
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "(%s) Failed to create new method call : %d - %s", __func__, -rtn, strerror(-rtn)); 
    goto finish;
  }

  rtn = sd_bus_message_append(m, "iiii", client_if, status, report_format, num_records);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "(%s) Failed to append data: %d - %s", __func__, -rtn, strerror(-rtn)); 
    goto finish;
  }

  WRITE_SDBUS_ARRAY_FROM_VECTOR(m, uint8_t, SD_BUS_TYPE_BYTE, data);

  rtn = sd_bus_call(g_sdbus_call, m, -1, nullptr, nullptr);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "(%s) Failed to call: %d - %s", __func__, -rtn, strerror(-rtn)); 
  }

finish:
  if( m != NULL ) sd_bus_message_unref(m);
  return ;
}

static void batchscan_threshold_cb(int client_if) {
  GATT_LOGD(LOGTAG "(%s) client_if : %d", __func__, client_if);

  int rtn;
  sd_bus_message *m = NULL;

  rtn = sd_bus_call_method(g_sdbus_call,
             GATT_BTAPP_SERVICE,            /* service to contact */
             GATT_BTAPP_OBJ_PATH,           /* object path */
             GATT_BTAPP_INTERFACE,          /* interface name */
             __func__,                      /* method name */
             NULL,                          /* object to return error in */
             &m,                            /* return message on success */
             "i",                           /* input signature */
             client_if);                    /* parameters */
  
  CHECK_DBUS_CALL_RESULT( rtn, m );
}

static void track_adv_event_cb(btgatt_track_adv_info_t* p_adv_track_info) {
  GATT_LOGD(LOGTAG "(%s) ",__func__);

  /* signature : yyyyyyiqsyayyay  */
  int rtn;
  sd_bus_message *m = NULL;

  rtn = sd_bus_message_new_method_call( g_sdbus_call,
                                        &m,
                                        GATT_BTAPP_SERVICE,            /* service to contact */
                                        GATT_BTAPP_OBJ_PATH,           /* object path */
                                        GATT_BTAPP_INTERFACE,          /* interface name */
                                        __func__);                     /* method name */
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "(%s) Failed to create new method call : %d - %s", __func__, -rtn, strerror(-rtn)); 
    goto finish;
  }

  rtn = sd_bus_message_append(m, "yyyyyyiqs", p_adv_track_info->client_if,
                                              p_adv_track_info->filt_index,
                                              p_adv_track_info->advertiser_state,
                                              p_adv_track_info->advertiser_info_present,
                                              p_adv_track_info->addr_type,
                                              p_adv_track_info->tx_power,
                                              (int)p_adv_track_info->rssi_value,
                                              p_adv_track_info->time_stamp,
                                              p_adv_track_info->bd_addr.ToString().c_str());
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "(%s) Failed to append data: %d - %s", __func__, -rtn, strerror(-rtn)); 
    goto finish;
  }

  rtn = sd_bus_message_append(m, "y", p_adv_track_info->adv_pkt_len);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "(%s) Failed to append data: %d - %s", __func__, -rtn, strerror(-rtn)); 
    goto finish;
  }

  rtn = sd_bus_message_append_array( m, 'y', (const void *)p_adv_track_info->p_adv_pkt_data, p_adv_track_info->adv_pkt_len);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "(%s) Failed to append array: %d - %s", __func__, -rtn, strerror(-rtn)); 
    goto finish;
  }

  rtn = sd_bus_message_append(m, "y", p_adv_track_info->scan_rsp_len);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "(%s) Failed to append data: %d - %s", __func__, -rtn, strerror(-rtn)); 
    goto finish;
  }

  rtn = sd_bus_message_append_array( m, 'y', (const void *)p_adv_track_info->p_scan_rsp_data, p_adv_track_info->scan_rsp_len);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "(%s) Failed to append array: %d - %s", __func__, -rtn, strerror(-rtn)); 
    goto finish;
  }

  rtn = sd_bus_call(g_sdbus_call, m, -1, nullptr, nullptr);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "(%s) Failed to call: %d - %s", __func__, -rtn, strerror(-rtn)); 
  }

finish:
  if( m != NULL ) sd_bus_message_unref(m);
  return ;
}

static void scan_filter_cfg_cb(uint8_t client_if, uint8_t filt_type,
                               uint8_t avbl_space, uint8_t action,
                               uint8_t status) {
  GATT_LOGD(LOGTAG "(%s) status : %d client_if : %d, filt_type: %d, avbl_space: %d, action:%d",
      __func__, status, client_if, filt_type, avbl_space, action);

  int rtn;
  sd_bus_message *m = NULL;

  rtn = sd_bus_call_method(g_sdbus_call,
             GATT_BTAPP_SERVICE,            /* service to contact */
             GATT_BTAPP_OBJ_PATH,           /* object path */
             GATT_BTAPP_INTERFACE,          /* interface name */
             __func__,                      /* method name */
             NULL,                          /* object to return error in */
             &m,                            /* return message on success */
             "yyyyy",                       /* input signature */
             client_if,                     /* parameters */
             filt_type,
             avbl_space,
             action,
             status);
  
  CHECK_DBUS_CALL_RESULT( rtn, m );
}

static void scan_filter_param_cb(uint8_t client_if, uint8_t avbl_space, uint8_t action,
                          uint8_t status) {
  GATT_LOGD(LOGTAG "(%s) status : %d client_if : %d, avbl_space: %d, action:%d",
      __func__, status, client_if, avbl_space, action);

  int rtn;
  sd_bus_message *m = NULL;

  rtn = sd_bus_call_method(g_sdbus_call,
             GATT_BTAPP_SERVICE,            /* service to contact */
             GATT_BTAPP_OBJ_PATH,           /* object path */
             GATT_BTAPP_INTERFACE,          /* interface name */
             __func__,                      /* method name */
             NULL,                          /* object to return error in */
             &m,                            /* return message on success */
             "yyyy",                         /* input signature */
             client_if,                     /* parameters */
             avbl_space,
             action,
             status);
  
  CHECK_DBUS_CALL_RESULT( rtn, m );
}

static void scan_filter_status_cb(uint8_t client_if, uint8_t action, uint8_t status) {
  GATT_LOGD(LOGTAG "(%s) status : %d client_if : %d, action:%d",
      __func__, status, client_if, action);

  int rtn;
  sd_bus_message *m = NULL;

  rtn = sd_bus_call_method(g_sdbus_call,
             GATT_BTAPP_SERVICE,            /* service to contact */
             GATT_BTAPP_OBJ_PATH,           /* object path */
             GATT_BTAPP_INTERFACE,          /* interface name */
             __func__,                      /* method name */
             NULL,                          /* object to return error in */
             &m,                            /* return message on success */
             "yyy",                         /* input signature */
             client_if,                     /* parameters */
             action,
             status);
  
  CHECK_DBUS_CALL_RESULT( rtn, m );
}

static void batchscan_cfg_storage_cb(uint8_t client_if, uint8_t status) {
  GATT_LOGD(LOGTAG "(%s) status : %d client_if : %d", __func__, status, client_if);

  int rtn;
  sd_bus_message *m = NULL;

  rtn = sd_bus_call_method(g_sdbus_call,
             GATT_BTAPP_SERVICE,            /* service to contact */
             GATT_BTAPP_OBJ_PATH,           /* object path */
             GATT_BTAPP_INTERFACE,          /* interface name */
             __func__,                      /* method name */
             NULL,                          /* object to return error in */
             &m,                            /* return message on success */
             "yy",                          /* input signature */
             client_if,                     /* parameters */
             status);
  
  CHECK_DBUS_CALL_RESULT( rtn, m );
}

static void  batchscan_start_cb(uint8_t client_if, uint8_t status) {
  GATT_LOGD(LOGTAG "(%s) status : %d client_if : %d", __func__, status, client_if);

  int rtn;
  sd_bus_message *m = NULL;

  rtn = sd_bus_call_method(g_sdbus_call,
             GATT_BTAPP_SERVICE,            /* service to contact */
             GATT_BTAPP_OBJ_PATH,           /* object path */
             GATT_BTAPP_INTERFACE,          /* interface name */
             __func__,                      /* method name */
             NULL,                          /* object to return error in */
             &m,                            /* return message on success */
             "yy",                          /* input signature */
             client_if,                     /* parameters */
             status);
  
  CHECK_DBUS_CALL_RESULT( rtn, m );
}

static void  batchscan_stop_cb(uint8_t client_if, uint8_t status) {
  GATT_LOGD(LOGTAG "(%s) status : %d client_if : %d",__func__, status, client_if);

  int rtn;
  sd_bus_message *m = NULL;

  rtn = sd_bus_call_method(g_sdbus_call,
             GATT_BTAPP_SERVICE,            /* service to contact */
             GATT_BTAPP_OBJ_PATH,           /* object path */
             GATT_BTAPP_INTERFACE,          /* interface name */
             __func__,                      /* method name */
             NULL,                          /* object to return error in */
             &m,                            /* return message on success */
             "yy",                          /* input signature */
             client_if,                     /* parameters */
             status);
  
  CHECK_DBUS_CALL_RESULT( rtn, m );
}

static void onSyncStarted(int reg_id, uint8_t status, uint16_t sync_handle,
                          uint8_t sid, uint8_t address_type, RawAddress address,
                          uint8_t phy, uint16_t interval) {
  GATT_LOGD(LOGTAG "(%s) reg_id: %d status: %d",__func__, reg_id, status);

  int rtn;
  sd_bus_message *m = NULL;

  rtn = sd_bus_call_method(g_sdbus_call,
             GATT_BTAPP_SERVICE,            /* service to contact */
             GATT_BTAPP_OBJ_PATH,           /* object path */
             GATT_BTAPP_INTERFACE,          /* interface name */
             __func__,                      /* method name */
             NULL,                          /* object to return error in */
             &m,                            /* return message on success */
             "iyqyysyq",                    /* input signature */
             reg_id,                        /* parameters */
             status,
             sync_handle,
             sid,
             address_type,
             address.ToString().c_str(),
             phy,
             interval);
  
  CHECK_DBUS_CALL_RESULT( rtn, m );
}

static void  onSyncLost(uint16_t sync_handle) {
  GATT_LOGD(LOGTAG "(%s) sync_handle: %d",__func__, sync_handle);

  int rtn;
  sd_bus_message *m = NULL;

  rtn = sd_bus_call_method(g_sdbus_call,
             GATT_BTAPP_SERVICE,            /* service to contact */
             GATT_BTAPP_OBJ_PATH,           /* object path */
             GATT_BTAPP_INTERFACE,          /* interface name */
             __func__,                      /* method name */
             NULL,                          /* object to return error in */
             &m,                            /* return message on success */
             "q",                           /* input signature */
             sync_handle);                  /* parameters */
  
  CHECK_DBUS_CALL_RESULT( rtn, m );
}


static void onSyncReport(uint16_t sync_handle, int8_t tx_power, int8_t rssi,
                         uint8_t data_status, std::vector<uint8_t> data) {
  GATT_LOGD(LOGTAG "(%s) sync_handle: %d data_status: %d",__func__, sync_handle, data_status);

  int rtn;
  sd_bus_message *m = NULL;

  rtn = sd_bus_message_new_method_call( g_sdbus_call,
                                        &m,
                                        GATT_BTAPP_SERVICE,            /* service to contact */
                                        GATT_BTAPP_OBJ_PATH,           /* object path */
                                        GATT_BTAPP_INTERFACE,          /* interface name */
                                        __func__);                     /* method name */
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "(%s) Failed to create new method call : %d - %s", __func__, -rtn, strerror(-rtn)); 
    goto finish;
  }

  rtn = sd_bus_message_append(m, "qiiy", sync_handle, (int)tx_power, (int)rssi, data_status);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "(%s) Failed to append data: %d - %s", __func__, -rtn, strerror(-rtn)); 
    goto finish;
  }

  WRITE_SDBUS_ARRAY_FROM_VECTOR(m, uint8_t, SD_BUS_TYPE_BYTE, data);

  rtn = sd_bus_call(g_sdbus_call, m, -1, nullptr, nullptr);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "(%s) Failed to call: %d - %s", __func__, -rtn, strerror(-rtn)); 
  }

finish:
  if( m != NULL ) sd_bus_message_unref(m);
  return ;
}



static void onSetAdvertisingData(uint8_t advertiser_id,
                            uint8_t status) {
  GATT_LOGD(LOGTAG "(%s) advertiser_id: %d status: %d",__func__, advertiser_id, status);

  int rtn;
  sd_bus_message *m = NULL;

  rtn = sd_bus_call_method(g_sdbus_call,
             GATT_BTAPP_SERVICE,            /* service to contact */
             GATT_BTAPP_OBJ_PATH,           /* object path */
             GATT_BTAPP_INTERFACE,          /* interface name */
             __func__,                      /* method name */
             NULL,                          /* object to return error in */
             &m,                            /* return message on success */
             "yy",                          /* input signature */
             advertiser_id,                 /* parameters */
             status);
  
  CHECK_DBUS_CALL_RESULT( rtn, m );
}

static void onSetScanResponseData(uint8_t advertiser_id,
                            uint8_t status) {
  GATT_LOGD(LOGTAG "(%s) advertiser_id: %d status: %d",__func__, advertiser_id, status);

  int rtn;
  sd_bus_message *m = NULL;

  rtn = sd_bus_call_method(g_sdbus_call,
             GATT_BTAPP_SERVICE,            /* service to contact */
             GATT_BTAPP_OBJ_PATH,           /* object path */
             GATT_BTAPP_INTERFACE,          /* interface name */
             __func__,                      /* method name */
             NULL,                          /* object to return error in */
             &m,                            /* return message on success */
             "yy",                          /* input signature */
             advertiser_id,                 /* parameters */
             status);
  
  CHECK_DBUS_CALL_RESULT( rtn, m );
}

static void onSetPeriodicAdvertisingParameters(uint8_t advertiser_id,
                            uint8_t status) {
  GATT_LOGD(LOGTAG "(%s) advertiser_id: %d status: %d",__func__, advertiser_id, status);

  int rtn;
  sd_bus_message *m = NULL;

  rtn = sd_bus_call_method(g_sdbus_call,
             GATT_BTAPP_SERVICE,            /* service to contact */
             GATT_BTAPP_OBJ_PATH,           /* object path */
             GATT_BTAPP_INTERFACE,          /* interface name */
             __func__,                      /* method name */
             NULL,                          /* object to return error in */
             &m,                            /* return message on success */
             "yy",                          /* input signature */
             advertiser_id,                 /* parameters */
             status);
  
  CHECK_DBUS_CALL_RESULT( rtn, m );
}

static void onSetPeriodicAdvertisingData(uint8_t advertiser_id,
                            uint8_t status) {
  GATT_LOGD(LOGTAG "(%s) advertiser_id: %d status: %d",__func__, advertiser_id, status);

  int rtn;
  sd_bus_message *m = NULL;

  rtn = sd_bus_call_method(g_sdbus_call,
             GATT_BTAPP_SERVICE,            /* service to contact */
             GATT_BTAPP_OBJ_PATH,           /* object path */
             GATT_BTAPP_INTERFACE,          /* interface name */
             __func__,                      /* method name */
             NULL,                          /* object to return error in */
             &m,                            /* return message on success */
             "yy",                          /* input signature */
             advertiser_id,                 /* parameters */
             status);
  
  CHECK_DBUS_CALL_RESULT( rtn, m );
}

static void getOwnAddressCb(uint8_t advertiser_id, uint8_t address_type,
                            RawAddress address) {
  GATT_LOGD(LOGTAG "(%s) advertiser_id: %d address_type: %d, address: %s",
      __func__, advertiser_id, address_type, address.ToString().c_str());

  int rtn;
  sd_bus_message *m = NULL;

  rtn = sd_bus_call_method(g_sdbus_call,
             GATT_BTAPP_SERVICE,            /* service to contact */
             GATT_BTAPP_OBJ_PATH,           /* object path */
             GATT_BTAPP_INTERFACE,          /* interface name */
             __func__,                      /* method name */
             NULL,                          /* object to return error in */
             &m,                            /* return message on success */
             "yy",                          /* input signature */
             advertiser_id,                 /* parameters */
             address_type,
             address.ToString().c_str());
  
  CHECK_DBUS_CALL_RESULT( rtn, m );
}

static void ble_advertising_set_started_cb(int reg_id, uint8_t advertiser_id,
                                           int8_t tx_power, uint8_t status) {
  GATT_LOGD(LOGTAG "(%s) reg_id: %d, advertiser_id: %d, tx_power: %d, status: %d,",
      __func__, reg_id, advertiser_id, tx_power, status);

  int rtn;
  sd_bus_message *m = NULL;

  rtn = sd_bus_call_method(g_sdbus_call,
             GATT_BTAPP_SERVICE,            /* service to contact */
             GATT_BTAPP_OBJ_PATH,           /* object path */
             GATT_BTAPP_INTERFACE,          /* interface name */
             __func__,                      /* method name */
             NULL,                          /* object to return error in */
             &m,                            /* return message on success */
             "iyiy",                        /* input signature */
             reg_id,                        /* parameters */
             advertiser_id,
             (int)tx_power,
             status);
  
  CHECK_DBUS_CALL_RESULT( rtn, m );

}

static void ble_advertising_set_timeout_cb(uint8_t advertiser_id,
                                           uint8_t status) {
  GATT_LOGD(LOGTAG "(%s) advertiser_id: %d status: %d",__func__, advertiser_id, status);

  int rtn;
  sd_bus_message *m = NULL;

  rtn = sd_bus_call_method(g_sdbus_call,
             GATT_BTAPP_SERVICE,            /* service to contact */
             GATT_BTAPP_OBJ_PATH,           /* object path */
             GATT_BTAPP_INTERFACE,          /* interface name */
             __func__,                      /* method name */
             NULL,                          /* object to return error in */
             &m,                            /* return message on success */
             "yy",                          /* input signature */
             advertiser_id,                 /* parameters */
             status);
  
  CHECK_DBUS_CALL_RESULT( rtn, m );
}

static void ble_advertising_set_enable_Cb(uint8_t advertiser_id, bool enable, uint8_t status) {
  GATT_LOGD(LOGTAG "(%s) advertiser_id: %d enable: %d, status: %d",__func__, advertiser_id, enable, status);

  int rtn;
  sd_bus_message *m = NULL;

  rtn = sd_bus_call_method(g_sdbus_call,
             GATT_BTAPP_SERVICE,            /* service to contact */
             GATT_BTAPP_OBJ_PATH,           /* object path */
             GATT_BTAPP_INTERFACE,          /* interface name */
             __func__,                      /* method name */
             NULL,                          /* object to return error in */
             &m,                            /* return message on success */
             "yiy",                         /* input signature */
             advertiser_id,                 /* parameters */
             (int)enable,
             status);
  
  CHECK_DBUS_CALL_RESULT( rtn, m );
}

static void ble_advertising_parameters_updated_cb(uint8_t advertiser_id,
                                             uint8_t status, int8_t tx_power) {
  GATT_LOGD(LOGTAG "(%s) advertiser_id: %d, tx_power: %d, status: %d,",
    __func__, advertiser_id, tx_power, status);

  int rtn;
  sd_bus_message *m = NULL;

  rtn = sd_bus_call_method(g_sdbus_call,
             GATT_BTAPP_SERVICE,            /* service to contact */
             GATT_BTAPP_OBJ_PATH,           /* object path */
             GATT_BTAPP_INTERFACE,          /* interface name */
             __func__,                      /* method name */
             NULL,                          /* object to return error in */
             &m,                            /* return message on success */
             "yyi",                         /* input signature */
             advertiser_id,                 /* parameters */
             status,
             (int)tx_power);
  
  CHECK_DBUS_CALL_RESULT( rtn, m );
}

static void ble_periodic_advertising_set_enable_Cb(uint8_t advertiser_id, bool enable,
                                uint8_t status) {
  GATT_LOGD(LOGTAG "(%s) advertiser_id: %d enable: %d, status: %d",
      __func__, advertiser_id, enable, status);

  int rtn;
  sd_bus_message *m = NULL;

  rtn = sd_bus_call_method(g_sdbus_call,
             GATT_BTAPP_SERVICE,            /* service to contact */
             GATT_BTAPP_OBJ_PATH,           /* object path */
             GATT_BTAPP_INTERFACE,          /* interface name */
             __func__,                      /* method name */
             NULL,                          /* object to return error in */
             &m,                            /* return message on success */
             "yiy",                         /* input signature */
             advertiser_id,                 /* parameters */
             (int)enable,
             status);
  
  CHECK_DBUS_CALL_RESULT( rtn, m );
}

static const btgatt_scanner_callbacks_t sGattScannerCallbacks = {
    scan_result_cb,
    batchscan_reports_cb,
    batchscan_threshold_cb,
    track_adv_event_cb,
};

static const btgatt_client_callbacks_t sGattClientCallbacks = {
    btgattc_register_app_cb,
    btgattc_open_cb,
    btgattc_close_cb,
    btgattc_search_complete_cb,
    btgattc_register_for_notification_cb,
    btgattc_notify_cb,
    btgattc_read_characteristic_cb,
    btgattc_write_characteristic_cb,
    btgattc_read_descriptor_cb,
    btgattc_write_descriptor_cb,
    btgattc_execute_write_cb,
    btgattc_remote_rssi_cb,
    btgattc_configure_mtu_cb,
    btgattc_congestion_cb,
    btgattc_get_gatt_db_cb,
    NULL, /* services_removed_cb */
    NULL, /* services_added_cb */
    btgattc_phy_updated_cb,
    btgattc_conn_updated_cb
};


static const btgatt_server_callbacks_t sGattServerCallbacks = {
    btgatts_register_app_cb,
    btgatts_connection_cb,
    btgatts_service_added_cb,
    btgatts_service_stopped_cb,
    btgatts_service_deleted_cb,
    btgatts_request_read_characteristic_cb,
    btgatts_request_read_descriptor_cb,
    btgatts_request_write_characteristic_cb,
    btgatts_request_write_descriptor_cb,
    btgatts_request_exec_write_cb,
    btgatts_response_confirmation_cb,
    btgatts_indication_sent_cb,
    btgatts_congestion_cb,
    btgatts_mtu_changed_cb,
    btgatts_phy_updated_cb,
    btgatts_conn_updated_cb
};


/**
 * GATT callbacks
 */

static const btgatt_callbacks_t sGattCallbacks = {
    sizeof(btgatt_callbacks_t), 
	&sGattClientCallbacks, 
	&sGattServerCallbacks,
    &sGattScannerCallbacks,
};

btgatt_interface_t* GattNativeInterfaceV2a::sGattIf=NULL;

GattNativeInterfaceV2a :: GattNativeInterfaceV2a(const bt_interface_t *bt_interface)
    : m_sdbusSlot(nullptr) {
  if (bluetooth_interface) return;

  bluetooth_interface = bt_interface;
  if (bluetooth_interface == NULL) {
    GATT_LOGE(LOGTAG "Bluetooth module is not loaded");
    return;
  }

  if (sGattIf != NULL) {
    GATT_LOGW(LOGTAG "Cleaning up Bluetooth GATT Interface before initializing...");
    sGattIf->cleanup();
    sGattIf = NULL;
  }


  sGattIf =
      (btgatt_interface_t*)bluetooth_interface->get_profile_interface(BT_PROFILE_GATT_ID);
  if (sGattIf == NULL) {
    GATT_LOGE(LOGTAG "Failed to get Bluetooth GATT Interface");
    return;
  }

  bt_status_t status = sGattIf->init(&sGattCallbacks);
  if (status != BT_STATUS_SUCCESS) {
    GATT_LOGE(LOGTAG "Failed to initialize Bluetooth GATT, status: %d", status);
    sGattIf = NULL;
    return;
  }

  //
  // dbus initialization, here!!!
  //
  if( !initSDBus() )  {
    GATT_LOGE(LOGTAG "Failed to initialize SDBus.");
    sGattIf = NULL;
    return;
  }
}

GattNativeInterfaceV2a :: ~GattNativeInterfaceV2a() {

  //
  // dbus de-initialization, here!!!
  //
  deinitSDBus();

  //
  //
  //
  if (!bluetooth_interface) return;

  if (sGattIf != NULL) {
    sGattIf->cleanup();
    sGattIf = NULL;
  }

  bluetooth_interface = NULL;
}

/** 
 * SDBus funcions
 */
bool GattNativeInterfaceV2a :: initSDBus()  {
  int res;

  GATT_LOGI(LOGTAG "::%s in\n", __func__);

  // Create DBus interface for Adapter functionalities
  static const sd_bus_vtable sSdGattVTable[] = {
      SD_BUS_VTABLE_START(0),

      SD_BUS_METHOD("gattClientGetDeviceTypeNative",                "s",    "i",      GattNativeInterfaceV2a::gattClientGetDeviceTypeNative,                SD_BUS_VTABLE_UNPRIVILEGED),
      SD_BUS_METHOD("gattClientRegisterAppNative",                  "s",    nullptr,  GattNativeInterfaceV2a::gattClientRegisterAppNative,                  SD_BUS_VTABLE_UNPRIVILEGED),
      SD_BUS_METHOD("gattClientUnregisterAppNative",                "i",    nullptr,  GattNativeInterfaceV2a::gattClientUnregisterAppNative,                SD_BUS_VTABLE_UNPRIVILEGED),
      SD_BUS_METHOD("registerScannerNative",                        "s",    nullptr,  GattNativeInterfaceV2a::registerScannerNative,                        SD_BUS_VTABLE_UNPRIVILEGED),
      SD_BUS_METHOD("unregisterScannerNative",                      "i",    nullptr,  GattNativeInterfaceV2a::unregisterScannerNative,                      SD_BUS_VTABLE_UNPRIVILEGED),
      SD_BUS_METHOD("gattClientScanNative",                         "i",    nullptr,  GattNativeInterfaceV2a::gattClientScanNative,                         SD_BUS_VTABLE_UNPRIVILEGED),
      SD_BUS_METHOD("gattClientConnectNative",                      "isiiii",nullptr, GattNativeInterfaceV2a::gattClientConnectNative,                      SD_BUS_VTABLE_UNPRIVILEGED),
      SD_BUS_METHOD("gattClientDisconnectNative",                   "isi",  nullptr,  GattNativeInterfaceV2a::gattClientDisconnectNative,                   SD_BUS_VTABLE_UNPRIVILEGED),
      SD_BUS_METHOD("gattClientSetPreferredPhyNative",              "isiii",nullptr,  GattNativeInterfaceV2a::gattClientSetPreferredPhyNative,              SD_BUS_VTABLE_UNPRIVILEGED),
      SD_BUS_METHOD("gattClientReadPhyNative",                      "is",   nullptr,  GattNativeInterfaceV2a::gattClientReadPhyNative,                      SD_BUS_VTABLE_UNPRIVILEGED),
      SD_BUS_METHOD("gattClientRefreshNative",                      "is",   nullptr,  GattNativeInterfaceV2a::gattClientRefreshNative,                      SD_BUS_VTABLE_UNPRIVILEGED),
      SD_BUS_METHOD("gattClientSearchServiceNative",                "iis",  nullptr,  GattNativeInterfaceV2a::gattClientSearchServiceNative,                SD_BUS_VTABLE_UNPRIVILEGED),
      SD_BUS_METHOD("gattClientDiscoverServiceByUuidNative",        "is",   nullptr,  GattNativeInterfaceV2a::gattClientDiscoverServiceByUuidNative,        SD_BUS_VTABLE_UNPRIVILEGED),
      SD_BUS_METHOD("gattClientGetGattDbNative",                    "i",    nullptr,  GattNativeInterfaceV2a::gattClientGetGattDbNative,                    SD_BUS_VTABLE_UNPRIVILEGED),
      SD_BUS_METHOD("gattClientReadCharacteristicNative",           "iii",  nullptr,  GattNativeInterfaceV2a::gattClientReadCharacteristicNative,           SD_BUS_VTABLE_UNPRIVILEGED),
      SD_BUS_METHOD("gattClientReadUsingCharacteristicUuidNative",  "isiii",nullptr,  GattNativeInterfaceV2a::gattClientReadUsingCharacteristicUuidNative,  SD_BUS_VTABLE_UNPRIVILEGED),
      SD_BUS_METHOD("gattClientReadDescriptorNative",               "iii",  nullptr,  GattNativeInterfaceV2a::gattClientReadDescriptorNative,               SD_BUS_VTABLE_UNPRIVILEGED),
      SD_BUS_METHOD("gattClientWriteCharacteristicNative",          "iiiiay",nullptr, GattNativeInterfaceV2a::gattClientWriteCharacteristicNative,          SD_BUS_VTABLE_UNPRIVILEGED),
      SD_BUS_METHOD("gattClientExecuteWriteNative",                 "ii",   nullptr,  GattNativeInterfaceV2a::gattClientExecuteWriteNative,                 SD_BUS_VTABLE_UNPRIVILEGED),
      SD_BUS_METHOD("gattClientWriteDescriptorNative",              "iiiay",nullptr,  GattNativeInterfaceV2a::gattClientWriteDescriptorNative,              SD_BUS_VTABLE_UNPRIVILEGED),
      SD_BUS_METHOD("gattClientRegisterForNotificationsNative",     "isii", nullptr,  GattNativeInterfaceV2a::gattClientRegisterForNotificationsNative,     SD_BUS_VTABLE_UNPRIVILEGED),
      SD_BUS_METHOD("gattClientReadRemoteRssiNative",               "is",   nullptr,  GattNativeInterfaceV2a::gattClientReadRemoteRssiNative,               SD_BUS_VTABLE_UNPRIVILEGED),
      SD_BUS_METHOD("gattSetScanParametersNative",                  "iiauau",nullptr, GattNativeInterfaceV2a::gattSetScanParametersNative,                  SD_BUS_VTABLE_UNPRIVILEGED),
      SD_BUS_METHOD("getOwnAddressNative",                          "i",    nullptr,  GattNativeInterfaceV2a::getOwnAddressNative,                          SD_BUS_VTABLE_UNPRIVILEGED),
      SD_BUS_METHOD("gattClientScanFilterParamAddNative",           "yyqqyyyyqqyq",    
                                                                            nullptr,  GattNativeInterfaceV2a::gattClientScanFilterParamAddNative,           SD_BUS_VTABLE_UNPRIVILEGED),
      SD_BUS_METHOD("gattClientScanFilterParamDeleteNative",        "yy",   nullptr,  GattNativeInterfaceV2a::gattClientScanFilterParamDeleteNative,        SD_BUS_VTABLE_UNPRIVILEGED),
      SD_BUS_METHOD("gattClientScanFilterParamClearAllNative",      "y",    nullptr,  GattNativeInterfaceV2a::gattClientScanFilterParamClearAllNative,      SD_BUS_VTABLE_UNPRIVILEGED),
      SD_BUS_METHOD("gattClientScanFilterAddNative",                "iia(ysyssayqqayay)",    
                                                                            nullptr,  GattNativeInterfaceV2a::gattClientScanFilterAddNative,                SD_BUS_VTABLE_UNPRIVILEGED),
      SD_BUS_METHOD("gattClientScanFilterClearNative",              "ii",   nullptr,  GattNativeInterfaceV2a::gattClientScanFilterClearNative,              SD_BUS_VTABLE_UNPRIVILEGED),
      SD_BUS_METHOD("gattClientScanFilterEnableNative",             "ii",   nullptr,  GattNativeInterfaceV2a::gattClientScanFilterEnableNative,             SD_BUS_VTABLE_UNPRIVILEGED),
      SD_BUS_METHOD("gattClientConfigureMTUNative",                 "ii",   nullptr,  GattNativeInterfaceV2a::gattClientConfigureMTUNative,                 SD_BUS_VTABLE_UNPRIVILEGED),
      SD_BUS_METHOD("gattConnectionParameterUpdateNative",          "isiiiiii",nullptr,  GattNativeInterfaceV2a::gattConnectionParameterUpdateNative,       SD_BUS_VTABLE_UNPRIVILEGED),
      SD_BUS_METHOD("gattClientConfigBatchScanStorageNative",       "iiii", nullptr,  GattNativeInterfaceV2a::gattClientConfigBatchScanStorageNative,       SD_BUS_VTABLE_UNPRIVILEGED),
      SD_BUS_METHOD("gattClientStartBatchScanNative",               "iiiiii",nullptr, GattNativeInterfaceV2a::gattClientStartBatchScanNative,               SD_BUS_VTABLE_UNPRIVILEGED),
      SD_BUS_METHOD("gattClientStopBatchScanNative",                "i",    nullptr,  GattNativeInterfaceV2a::gattClientStopBatchScanNative,                SD_BUS_VTABLE_UNPRIVILEGED),
      SD_BUS_METHOD("gattClientReadScanReportsNative",              "ii",   nullptr,  GattNativeInterfaceV2a::gattClientReadScanReportsNative,              SD_BUS_VTABLE_UNPRIVILEGED),

      SD_BUS_METHOD("gattServerRegisterAppNative",                  "s",    nullptr,  GattNativeInterfaceV2a::gattServerRegisterAppNative,                  SD_BUS_VTABLE_UNPRIVILEGED),
      SD_BUS_METHOD("gattServerUnregisterAppNative",                "i",    nullptr,  GattNativeInterfaceV2a::gattServerUnregisterAppNative,                SD_BUS_VTABLE_UNPRIVILEGED),
      SD_BUS_METHOD("gattServerConnectNative",                      "isii", nullptr,  GattNativeInterfaceV2a::gattServerConnectNative,                      SD_BUS_VTABLE_UNPRIVILEGED),
      SD_BUS_METHOD("gattServerDisconnectNative",                   "isi",  nullptr,  GattNativeInterfaceV2a::gattServerDisconnectNative,                   SD_BUS_VTABLE_UNPRIVILEGED),
      SD_BUS_METHOD("gattServerSetPreferredPhyNative",              "isiii",nullptr,  GattNativeInterfaceV2a::gattServerSetPreferredPhyNative,              SD_BUS_VTABLE_UNPRIVILEGED),
      SD_BUS_METHOD("gattServerReadPhyNative",                      "is",   nullptr,  GattNativeInterfaceV2a::gattServerReadPhyNative,                      SD_BUS_VTABLE_UNPRIVILEGED),
      SD_BUS_METHOD("gattServerAddServiceNative",                   "ia(qsiqqqyq)",   
                                                                            nullptr,  GattNativeInterfaceV2a::gattServerAddServiceNative,                   SD_BUS_VTABLE_UNPRIVILEGED),
      SD_BUS_METHOD("gattServerStopServiceNative",                  "ii",   nullptr,  GattNativeInterfaceV2a::gattServerStopServiceNative,                  SD_BUS_VTABLE_UNPRIVILEGED),
      SD_BUS_METHOD("gattServerDeleteServiceNative",                "ii",   nullptr,  GattNativeInterfaceV2a::gattServerDeleteServiceNative,                SD_BUS_VTABLE_UNPRIVILEGED),
      SD_BUS_METHOD("gattServerSendIndicationNative",               "iiiay",nullptr,  GattNativeInterfaceV2a::gattServerSendIndicationNative,               SD_BUS_VTABLE_UNPRIVILEGED),
      SD_BUS_METHOD("gattServerSendNotificationNative",             "iiiay",nullptr,  GattNativeInterfaceV2a::gattServerSendNotificationNative,             SD_BUS_VTABLE_UNPRIVILEGED),
      SD_BUS_METHOD("gattServerSendResponseNative",                 "iiiiiiayi",nullptr,  GattNativeInterfaceV2a::gattServerSendResponseNative,             SD_BUS_VTABLE_UNPRIVILEGED),
      SD_BUS_METHOD("startAdvertisingSetNative",                    "quuyiyyyayayyqqqayiii",
                                                                            nullptr,  GattNativeInterfaceV2a::startAdvertisingSetNative,                    SD_BUS_VTABLE_UNPRIVILEGED),
      SD_BUS_METHOD("stopAdvertisingSetNative",                     "i",    nullptr,  GattNativeInterfaceV2a::stopAdvertisingSetNative,                     SD_BUS_VTABLE_UNPRIVILEGED),
      SD_BUS_METHOD("enableAdvertisingSetNative",                   "iiii", nullptr,  GattNativeInterfaceV2a::enableAdvertisingSetNative,                   SD_BUS_VTABLE_UNPRIVILEGED),
      SD_BUS_METHOD("setAdvertisingDataNative",                     "iay",  nullptr,  GattNativeInterfaceV2a::setAdvertisingDataNative,                     SD_BUS_VTABLE_UNPRIVILEGED),
      SD_BUS_METHOD("setScanResponseDataNative",                    "iay",  nullptr,  GattNativeInterfaceV2a::setScanResponseDataNative,                    SD_BUS_VTABLE_UNPRIVILEGED),
      SD_BUS_METHOD("setAdvertisingParametersNative",               "iquuyiyyy",  
                                                                            nullptr,  GattNativeInterfaceV2a::setAdvertisingParametersNative,               SD_BUS_VTABLE_UNPRIVILEGED),
      SD_BUS_METHOD("setPeriodicAdvertisingParametersNative",       "iyqqq",nullptr,  GattNativeInterfaceV2a::setPeriodicAdvertisingParametersNative,       SD_BUS_VTABLE_UNPRIVILEGED),
      SD_BUS_METHOD("setPeriodicAdvertisingDataNative",             "iay",  nullptr,  GattNativeInterfaceV2a::setPeriodicAdvertisingDataNative,             SD_BUS_VTABLE_UNPRIVILEGED),
      SD_BUS_METHOD("setPeriodicAdvertisingEnableNative",           "ii",   nullptr,  GattNativeInterfaceV2a::setPeriodicAdvertisingEnableNative,           SD_BUS_VTABLE_UNPRIVILEGED),
      SD_BUS_METHOD("startSyncNative",                              "isiii",nullptr,  GattNativeInterfaceV2a::startSyncNative,                              SD_BUS_VTABLE_UNPRIVILEGED),
      SD_BUS_METHOD("stopSyncNative",                               "i",    nullptr,  GattNativeInterfaceV2a::stopSyncNative,                               SD_BUS_VTABLE_UNPRIVILEGED),
      SD_BUS_METHOD("gattTestNative",                               "issiiiii",nullptr,GattNativeInterfaceV2a::gattTestNative,                              SD_BUS_VTABLE_UNPRIVILEGED),

      SD_BUS_VTABLE_END};

  res = sd_bus_request_name(g_sdbus, DBUS_SVC_NAME, 0);
  if (res < 0) {
    GATT_LOGE(LOGTAG " Failed to get name(%s): %d - %s\n",  DBUS_SVC_NAME, -res, strerror(-res));
    return false;
  }

  res = sd_bus_add_object_vtable(g_sdbus, &m_sdbusSlot, DBUS_OBJ_PATH,
                                 DBUS_IF_NAME, sSdGattVTable, this);
  if (res < 0) {
    GATT_LOGE(LOGTAG "interface init failed on path %s: %d - %s\n",
                   DBUS_OBJ_PATH, -res, strerror(-res));
    return false;
  }

  return open_sdbus_call();
}

void GattNativeInterfaceV2a :: deinitSDBus()  {
  if( m_sdbusSlot != nullptr )  {
    sd_bus_slot_unref(m_sdbusSlot);
    m_sdbusSlot = nullptr;
  }

  close_sdbus_call();

  return;
}

/**
 * Native Client functions
 */

int GattNativeInterfaceV2a :: gattClientGetDeviceTypeNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error)  {
  string address;

  int rtn = -1;
  const char *p_address;

  CHECK_GATT_IF(m);
  
  rtn = sd_bus_message_read( m, "s", &p_address);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "::%s Failed to read parameters: %d - %s\n", __func__, -rtn, strerror(-rtn));
  }
  else  {
    address = std::string(p_address);
    rtn = sGattIf->client->get_device_type(str2addr(address));

    GATT_LOGI(LOGTAG "::%s get_device_type address:%s, %s, rtn:%d", __func__, address.c_str(), p_address, rtn);
  }

  return sd_bus_reply_method_return(m, "i", rtn);
}

int GattNativeInterfaceV2a :: gattClientRegisterAppNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error)  {
  btapp::Uuid uuid;
  bool is_valid;
  const char *p_uuid;
  int rtn, res;

  CHECK_GATT_IF(m);

  rtn = sd_bus_message_read( m, "s", &p_uuid);
  res = sd_bus_reply_method_return(m, nullptr);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "::%s Failed to read parameters: %d - %s\n", __func__, -rtn, strerror(-rtn));
  }
  else  {
    uuid = btapp::Uuid::FromString(p_uuid, &is_valid);
    if( is_valid )  {
      sGattIf->client->register_client(btAppUuid2bluetoothUuid(uuid));
      GATT_LOGI(LOGTAG "::%s register_client uuid:%s", __func__, p_uuid);
    }
  }

  return res;
}

int GattNativeInterfaceV2a :: gattClientUnregisterAppNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error)  {
  int clientIf;
  int rtn, res;

  CHECK_GATT_IF(m);

  rtn = sd_bus_message_read( m, "i", &clientIf);
  res = sd_bus_reply_method_return(m, nullptr);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "::%s Failed to read parameters: %d - %s\n", __func__, -rtn, strerror(-rtn));
  }
  else  {
    GATT_LOGI(LOGTAG "::%s clientIf:%d, %d", __func__, clientIf, sizeof(clientIf));
    sGattIf->client->unregister_client(clientIf);
  }

  return res;
}

int GattNativeInterfaceV2a :: registerScannerNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error)  {
  btapp::Uuid uuid;

  bool is_valid;
  const char *p_uuid;
  int rtn, res;

  GATT_LOGI(LOGTAG "::%s in", __func__);

  CHECK_GATT_IF(m);

  rtn = sd_bus_message_read( m, "s", &p_uuid);
  res = sd_bus_reply_method_return(m, nullptr);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "::%s Failed to read parameters: %d - %s\n", __func__, -rtn, strerror(-rtn));
  }
  else  {
    GATT_LOGI(LOGTAG "::%s uuid:%s", __func__, p_uuid);

    uuid = btapp::Uuid::FromString(p_uuid, &is_valid);
    if( is_valid )  {
      GATT_LOGI(LOGTAG "::%s RegisterScanner uuid:%s", __func__, p_uuid);
      sGattIf->scanner->RegisterScanner( base::Bind(&register_scanner_cb, btAppUuid2bluetoothUuid(uuid)));
    }
  }
  GATT_LOGI(LOGTAG "::%s exit", __func__);

  return res;
}

int GattNativeInterfaceV2a :: unregisterScannerNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error)  {
  int scanner_id;

  int rtn, res;

  CHECK_GATT_IF(m);

  rtn = sd_bus_message_read( m, "i", &scanner_id);
  res = sd_bus_reply_method_return(m, nullptr);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "::%s Failed to read parameters: %d - %s\n", __func__, -rtn, strerror(-rtn));
  }
  else  {
    GATT_LOGI(LOGTAG "::%s scanner_id:%d", __func__, scanner_id);
    sGattIf->scanner->Unregister(scanner_id);
  }

  return res;
}

int GattNativeInterfaceV2a :: gattClientScanNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error)  {
  int start;

  int rtn, res;

  CHECK_GATT_IF(m);

  rtn = sd_bus_message_read( m, "i", &start);
  res = sd_bus_reply_method_return(m, nullptr);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "::%s Failed to read parameters: %d - %s\n", __func__, -rtn, strerror(-rtn));
  }
  else  {
    GATT_LOGI(LOGTAG "::%s start:%d", __func__, start);
    sGattIf->scanner->Scan((bool)start);
    GATT_LOGI(LOGTAG "::%s Scan() finished!!", __func__);
  }

  return res;
}

int GattNativeInterfaceV2a :: gattClientConnectNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error)  {
  int clientIf;
  string address;
  int isDirect;
  int transport;
  int opportunistic;
  int initiating_phys;

  int rtn, res;
  const char *p_address;

  CHECK_GATT_IF(m);

  rtn = sd_bus_message_read( m, "isiiii", &clientIf, &p_address, &isDirect, &transport, &opportunistic, &initiating_phys);
  res = sd_bus_reply_method_return(m, nullptr);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "::%s Failed to read parameters: %d - %s\n", __func__, -rtn, strerror(-rtn));
  }
  else  {
    address = std::string(p_address);
    GATT_LOGI(LOGTAG "::%s clientIf:%d, address:%s, isDirect:%d, transport:%d, opportunistic:%d, initiating_phys:%d", __func__,
                clientIf, address.c_str(), (bool)isDirect, transport, (bool)opportunistic, initiating_phys);
    sGattIf->client->connect(clientIf, str2addr(address), isDirect, transport, opportunistic, initiating_phys);
  }

  return res;
}

int GattNativeInterfaceV2a :: gattClientDisconnectNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error)  {
  int clientIf;
  string address;
  int conn_id;

  int rtn, res;
  const char *p_address;

  CHECK_GATT_IF(m);

  rtn = sd_bus_message_read( m, "isi", &clientIf, &p_address, &conn_id);
  res = sd_bus_reply_method_return(m, nullptr);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "::%s Failed to read parameters: %d - %s\n", __func__, -rtn, strerror(-rtn));
  }
  else  {
    address = std::string(p_address);
    GATT_LOGI(LOGTAG "::%s clientIf:%d, address:%s, conn_id:%d", __func__, clientIf, address.c_str(), conn_id);

    sGattIf->client->disconnect(clientIf, str2addr(address), conn_id);
  }

  return res;
}

int GattNativeInterfaceV2a :: gattClientSetPreferredPhyNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error)  {
  int clientIf;
  string address;
  int tx_phy, rx_phy, phy_options;

  int rtn, res;
  const char *p_address;

  CHECK_GATT_IF(m);

  rtn = sd_bus_message_read( m, "isiii", &clientIf, &p_address, &tx_phy, &rx_phy, &phy_options);
  res = sd_bus_reply_method_return(m, nullptr);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "::%s Failed to read parameters: %d - %s\n", __func__, -rtn, strerror(-rtn));
  }
  else  {
    address = std::string(p_address);
    GATT_LOGI(LOGTAG "::%s clientIf:%d, address:%s, tx_phy:%d, rx_phy:%d, phy_options:%d", __func__,
                            clientIf, address.c_str(), tx_phy, rx_phy, phy_options);

    sGattIf->client->set_preferred_phy(str2addr(address), tx_phy, rx_phy, phy_options);
  }

  return res;
}

int GattNativeInterfaceV2a :: gattClientReadPhyNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error)  {
  int clientIf;
  string address;

  int rtn, res;
  const char *p_address;

  CHECK_GATT_IF(m);

  rtn = sd_bus_message_read( m, "is", &clientIf, &p_address);
  res = sd_bus_reply_method_return(m, nullptr);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "::%s Failed to read parameters: %d - %s\n", __func__, -rtn, strerror(-rtn));
  }
  else  {
    address = std::string(p_address);
    GATT_LOGI(LOGTAG "::%s clientIf:%d, address:%s", __func__, clientIf, address.c_str());

    RawAddress bda = str2addr(address);
    sGattIf->client->read_phy(bda, base::Bind(&readClientPhyCb, clientIf, bda));
  }

  return res;
}

int GattNativeInterfaceV2a :: gattClientRefreshNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error)  {
  int clientIf;
  string address;

  int rtn, res;
  const char *p_address;

  CHECK_GATT_IF(m);

  rtn = sd_bus_message_read( m, "is", &clientIf, &p_address);
  res = sd_bus_reply_method_return(m, nullptr);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "::%s Failed to read parameters: %d - %s\n", __func__, -rtn, strerror(-rtn));
  }
  else  {
    address = std::string(p_address);
    GATT_LOGI(LOGTAG "::%s clientIf:%d, address:%s", __func__, clientIf, address.c_str());

    sGattIf->client->refresh(clientIf, str2addr(address));
  }

  return res;
}

int GattNativeInterfaceV2a :: gattClientSearchServiceNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error)  {
  int conn_id;
  int search_all;
  btapp::Uuid uuid;

  bool is_valid;
  const char *p_uuid;
  int rtn, res;

  CHECK_GATT_IF(m);

  rtn = sd_bus_message_read( m, "iis", &conn_id, &search_all, &p_uuid);
  res = sd_bus_reply_method_return(m, nullptr);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "::%s Failed to read parameters: %d - %s\n", __func__, -rtn, strerror(-rtn));
  }
  else  {
    uuid = btapp::Uuid::FromString(p_uuid, &is_valid);
    if( is_valid || search_all )  {
      bluetooth::Uuid uuid1 = btAppUuid2bluetoothUuid(uuid);
      sGattIf->client->search_service(conn_id, search_all ? 0 : &uuid1);
      GATT_LOGI(LOGTAG "::%s conn_id:%d, search_all:%d, uuid:%s", __func__, conn_id, (bool)search_all, p_uuid);
    }
  }

  return res;
}

int GattNativeInterfaceV2a :: gattClientDiscoverServiceByUuidNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error)  {
  int conn_id;
  btapp::Uuid uuid;

  bool is_valid;
  const char *p_uuid;
  int rtn, res;

  CHECK_GATT_IF(m);

  rtn = sd_bus_message_read( m, "is", &conn_id, &p_uuid);
  res = sd_bus_reply_method_return(m, nullptr);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "::%s Failed to read parameters: %d - %s\n", __func__, -rtn, strerror(-rtn));
  }
  else  {
    uuid = btapp::Uuid::FromString(p_uuid, &is_valid);
    if( is_valid )  {
      sGattIf->client->btif_gattc_discover_service_by_uuid(conn_id, btAppUuid2bluetoothUuid(uuid));
      GATT_LOGI(LOGTAG "::%s conn_id:%d, uuid:%s", __func__, conn_id, p_uuid);
    }
  }

  return res;
}

int GattNativeInterfaceV2a :: gattClientGetGattDbNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error)  {
  int conn_id;

  int rtn, res;

  CHECK_GATT_IF(m);

  rtn = sd_bus_message_read( m, "i", &conn_id);
  res = sd_bus_reply_method_return(m, nullptr);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "::%s Failed to read parameters: %d - %s\n", __func__, -rtn, strerror(-rtn));
  }
  else  {
    GATT_LOGI(LOGTAG "::%s conn_id:%d", __func__, conn_id);
    sGattIf->client->get_gatt_db(conn_id);
  }

  return res;
}


int GattNativeInterfaceV2a :: gattClientReadCharacteristicNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error)  {
  int conn_id;
  int handle;
  int authReq;

  int rtn, res;

  CHECK_GATT_IF(m);

  rtn = sd_bus_message_read( m, "iii", &conn_id, &handle, &authReq);
  res = sd_bus_reply_method_return(m, nullptr);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "::%s Failed to read parameters: %d - %s\n", __func__, -rtn, strerror(-rtn));
  }
  else  {
    GATT_LOGI(LOGTAG "::%s conn_id:%d, handle:%d, authReq:%d", __func__, conn_id, handle, authReq);
    sGattIf->client->read_characteristic(conn_id, handle, authReq);
  }

  return res;
}

int GattNativeInterfaceV2a :: gattClientReadUsingCharacteristicUuidNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error)  {
  int conn_id;
  btapp::Uuid uuid;
  int s_handle;
  int e_handle;
  int authReq;

  bool is_valid;
  const char *p_uuid;
  int rtn, res;

  CHECK_GATT_IF(m);

  rtn = sd_bus_message_read( m, "isiii", &conn_id, &p_uuid, &s_handle, &e_handle, &authReq);
  res = sd_bus_reply_method_return(m, nullptr);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "::%s Failed to read parameters: %d - %s\n", __func__, -rtn, strerror(-rtn));
  }
  else  {
    uuid = btapp::Uuid::FromString(p_uuid, &is_valid);
    if( is_valid )  {
      sGattIf->client->read_using_characteristic_uuid(conn_id, btAppUuid2bluetoothUuid(uuid), s_handle,
                                                      e_handle, authReq);

      GATT_LOGI(LOGTAG "::%s conn_id:%d, uuid:%s, s_handle:%d, e_handle:%d, authReq:%d", __func__, 
                                                      conn_id, p_uuid, s_handle, e_handle, authReq);
    }
  }

  return res;
}

int GattNativeInterfaceV2a :: gattClientReadDescriptorNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error)  {
  int conn_id;
  int handle;
  int authReq;

  int rtn, res;

  CHECK_GATT_IF(m);

  rtn = sd_bus_message_read( m, "iii", &conn_id, &handle, &authReq);
  res = sd_bus_reply_method_return(m, nullptr);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "::%s Failed to read parameters: %d - %s\n", __func__, -rtn, strerror(-rtn));
  }
  else  {
    GATT_LOGI(LOGTAG "::%s conn_id:%d, handle:%d, authReq:%d", __func__, conn_id, handle, authReq);
    sGattIf->client->read_descriptor(conn_id, handle, authReq);
  }

  return res;
}

int GattNativeInterfaceV2a :: gattClientWriteCharacteristicNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error)  {
  int conn_id;
  int handle;
  int write_type;
  int auth_req;
  std::vector<uint8_t> vect_val;

  int rtn, res;

  CHECK_GATT_IF(m);

  rtn = sd_bus_message_read( m, "iiii", &conn_id, &handle, &write_type, &auth_req);
  res = sd_bus_reply_method_return(m, nullptr);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "::%s Failed to read parameters: %d - %s\n", __func__, -rtn, strerror(-rtn));
    return res;
  }

  READ_SDBUS_ARRAY_TO_VECTOR(m, uint8_t, SD_BUS_TYPE_BYTE, vect_val);

  if (vect_val.size() == 0) {
    GATT_LOGE(LOGTAG "::%s ignoring NULL array", __func__);
  }
  else  {
    std::stringstream ss;
    //std::copy(vect_val.begin(), vect_val.end(), std::ostream_iterator<uint8_t>(ss, ","));
    for(auto &value:vect_val)  ss << uint32_t(value) << ",";


    GATT_LOGI(LOGTAG "::%s arg - conn_id:%d, handle:%d, write_type:%d, auth_req:%d, vert_val:%s", 
                  __func__, conn_id, handle, write_type, auth_req, ss.str().c_str());
    sGattIf->client->write_characteristic(conn_id, handle, write_type, auth_req, std::move(vect_val));
  }

  return res;
}

int GattNativeInterfaceV2a :: gattClientExecuteWriteNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error)  {
  int conn_id;
  int execute;

  int rtn, res;

  CHECK_GATT_IF(m);

  rtn = sd_bus_message_read( m, "ii", &conn_id, &execute);
  res = sd_bus_reply_method_return(m, nullptr);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "::%s Failed to read parameters: %d - %s\n", __func__, -rtn, strerror(-rtn));
  }
  else  {
    GATT_LOGI(LOGTAG "::%s conn_id:%d, execute:%d", __func__, conn_id, execute);
    sGattIf->client->execute_write(conn_id, execute ? 1 : 0);
  }

  return res;
}

int GattNativeInterfaceV2a :: gattClientWriteDescriptorNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error)  {
  int conn_id;
  int handle;
  int auth_req;
  std::vector<uint8_t> vect_val;

  int rtn, res;

  CHECK_GATT_IF(m);

  rtn = sd_bus_message_read( m, "iii", &conn_id, &handle, &auth_req);
  res = sd_bus_reply_method_return(m, nullptr);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "::%s Failed to read parameters: %d - %s\n", __func__, -rtn, strerror(-rtn));
    return res;
  }

  READ_SDBUS_ARRAY_TO_VECTOR(m, uint8_t, SD_BUS_TYPE_BYTE, vect_val);

  if (vect_val.size() == 0) {
    GATT_LOGE(LOGTAG "::%s ignoring NULL array", __func__);
  }
  else  {
    std::stringstream ss;
    for(auto &value:vect_val)  ss << uint32_t(value) << ",";

    GATT_LOGI(LOGTAG "::%s conn_id:%d, handle:%d, auth_req:%d, vert_val:%s", 
                  __func__, conn_id, handle, auth_req, ss.str().c_str());
    sGattIf->client->write_descriptor(conn_id, handle, auth_req, std::move(vect_val));
  }

  return res;
}

int GattNativeInterfaceV2a :: gattClientRegisterForNotificationsNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error)  {
  int clientIf;
  string address;
  int handle;
  int enable;

  int rtn, res;
  const char *p_address;

  CHECK_GATT_IF(m);

  rtn = sd_bus_message_read( m, "isii", &clientIf, &p_address, &handle, &enable);
  res = sd_bus_reply_method_return(m, nullptr);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "::%s Failed to read parameters: %d - %s\n", __func__, -rtn, strerror(-rtn));
  }
  else  {
    address = std::string(p_address);
    GATT_LOGI(LOGTAG "::%s clientIf:%d, address:%s, handle:%d, enable:%d", __func__, clientIf, address.c_str(), handle, enable);

    RawAddress bd_addr = str2addr(address);
    if (enable)
      sGattIf->client->register_for_notification(clientIf, bd_addr, handle);
    else
      sGattIf->client->deregister_for_notification(clientIf, bd_addr, handle);
  }

  return res;
}

int GattNativeInterfaceV2a :: gattClientReadRemoteRssiNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error)  {
  int clientif;
  string address;

  int rtn, res;
  const char *p_address;

  CHECK_GATT_IF(m);

  rtn = sd_bus_message_read( m, "is", &clientif, &p_address);
  res = sd_bus_reply_method_return(m, nullptr);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "::%s Failed to read parameters: %d - %s\n", __func__, -rtn, strerror(-rtn));
  }
  else  {
    address = std::string(p_address);
    GATT_LOGI(LOGTAG "::%s clientif:%d, address:%s", __func__, clientif, address.c_str());

    sGattIf->client->read_remote_rssi(clientif, str2addr(address));
  }

  return res;
}

int GattNativeInterfaceV2a :: gattSetScanParametersNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error)  {
  int client_if;
  int scan_phy;
  std::vector<uint32_t> scan_interval;
  std::vector<uint32_t> scan_window;

  int rtn, res;

  CHECK_GATT_IF(m);

  rtn = sd_bus_message_read( m, "ii", &client_if, &scan_phy);
  res = sd_bus_reply_method_return(m, nullptr);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "::%s Failed to read parameters: %d - %s\n", __func__, -rtn, strerror(-rtn));
    return res;
  }

  READ_SDBUS_ARRAY_TO_VECTOR(m, uint32_t, SD_BUS_TYPE_UINT32, scan_interval);
  READ_SDBUS_ARRAY_TO_VECTOR(m, uint32_t, SD_BUS_TYPE_UINT32, scan_window);

  std::stringstream ss1, ss2;
  for(auto &value:scan_interval)  ss1 << uint32_t(value) << ",";
  for(auto &value:scan_window)    ss2 << uint32_t(value) << ",";

  GATT_LOGI(LOGTAG "::%s client_if:%d, scan_phy:%d, scan_interval:%s, scan_window:%s", 
                  __func__, client_if, scan_phy, ss1.str().c_str(), ss2.str().c_str());
  sGattIf->scanner->SetScanParameters( scan_phy, scan_interval, scan_window, base::Bind(&scan_params_cmpl_cb, client_if));

  return res;
}

int GattNativeInterfaceV2a :: getOwnAddressNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error)  {
  int advertiser_id;

  int rtn, res;

  CHECK_GATT_IF(m);

  rtn = sd_bus_message_read( m, "i", &advertiser_id);
  res = sd_bus_reply_method_return(m, nullptr);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "::%s Failed to read parameters: %d - %s\n", __func__, -rtn, strerror(-rtn));
  }
  else  {
    GATT_LOGI(LOGTAG "::%s advertiser_id:%d", __func__, advertiser_id);
    sGattIf->advertiser->GetOwnAddress(advertiser_id, base::Bind(&getOwnAddressCb, advertiser_id));
  }

  return res;
}

template<typename T, typename... Args>
static std::unique_ptr<T> make_unique(Args&&... args)
{
  return std::unique_ptr<T>(new T(std::forward<Args>(args)...));
}

int GattNativeInterfaceV2a :: gattClientScanFilterParamAddNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error)  {
  uint8_t client_if;
  uint8_t filt_index;
  std::unique_ptr<btgatt_filt_param_setup_t> filt_params = make_unique<btgatt_filt_param_setup_t>();

  int rtn, res;

  GATT_LOGD(LOGTAG "::%s in", __func__);

  CHECK_GATT_IF(m);

  res = sd_bus_reply_method_return(m, nullptr);
  /* "yy" - client_if, filt_index */
  rtn = sd_bus_message_read( m, "yy", &client_if, &filt_index);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "::%s Failed to read parameters: %d - %s\n", __func__, -rtn, strerror(-rtn));
    return res;
  }
  GATT_LOGD(LOGTAG "::%s client_if:%d, filt_index:%d", __func__, client_if, filt_index);

  /* "qqyyyyqqyq" - btgatt_filt_param_setup_t  */ 
  rtn = sd_bus_message_read( m, "qqyyyyqqyq",   &filt_params->feat_seln,
                                                &filt_params->list_logic_type,
                                                &filt_params->filt_logic_type,
                                                &filt_params->rssi_high_thres,
                                                &filt_params->rssi_low_thres,
                                                &filt_params->dely_mode,
                                                &filt_params->found_timeout,
                                                &filt_params->lost_timeout,
                                                &filt_params->found_timeout_cnt,
                                                &filt_params->num_of_tracking_entries);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "::%s Failed to read parameters: %d - %s\n", __func__, -rtn, strerror(-rtn));
    return res;
  }
  GATT_LOGD(LOGTAG "::%s client_if:%d, filt_index:%d, feat_seln:%d, found_timeout:%d", __func__, client_if, filt_index,
                                                                                          filt_params->feat_seln, filt_params->found_timeout);

#if 1
  const int add_scan_filter_params_action = 0;

  sGattIf->scanner->ScanFilterParamSetup(
      client_if, add_scan_filter_params_action, filt_index,
      std::move(filt_params), base::Bind(&scan_filter_param_cb, client_if));
#endif
  GATT_LOGD(LOGTAG "::%s ScanFilterParamSetup() finished!!", __func__);

  return res;
}

int GattNativeInterfaceV2a :: gattClientScanFilterParamDeleteNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error)  {
  uint8_t client_if;
  uint8_t filt_index;

  const int delete_scan_filter_params_action = 1;

  int rtn, res;

  CHECK_GATT_IF(m);

  rtn = sd_bus_message_read( m, "yy", &client_if, &filt_index);
  res = sd_bus_reply_method_return(m, nullptr);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "::%s Failed to read parameters: %d - %s\n", __func__, -rtn, strerror(-rtn));
  }
  else  {
    GATT_LOGI(LOGTAG "::%s client_if:%d, filt_index:%d", __func__, client_if, filt_index);
    sGattIf->scanner->ScanFilterParamSetup(
        client_if, delete_scan_filter_params_action, filt_index, nullptr,
        base::Bind(&scan_filter_param_cb, client_if));
  }

  return res;
}

int GattNativeInterfaceV2a :: gattClientScanFilterParamClearAllNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error)  {
  uint8_t client_if;

  const int clear_scan_filter_params_action = 2;

  int rtn, res;

  CHECK_GATT_IF(m);

  rtn = sd_bus_message_read( m, "y", &client_if);
  res = sd_bus_reply_method_return(m, nullptr);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "::%s Failed to read parameters: %d - %s\n", __func__, -rtn, strerror(-rtn));
  }
  else  {
    GATT_LOGI(LOGTAG "::%s client_if:%d", __func__, client_if);
    sGattIf->scanner->ScanFilterParamSetup(
        client_if, clear_scan_filter_params_action, 0 /* index, unused */,
        nullptr, base::Bind(&scan_filter_param_cb, client_if));
  }

  return res;
}

int GattNativeInterfaceV2a :: gattClientScanFilterAddNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error)  {
  int client_if;
  int filter_index;
  std::vector<apcf_command_t> filters;

  int rtn, res;

  CHECK_GATT_IF(m);

  /* "ii" - client_if, filter_index */
  rtn = sd_bus_message_read( m, "ii", &client_if, filter_index);
  res = sd_bus_reply_method_return(m, nullptr);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "::%s Failed to read parameters: %d - %s\n", __func__, -rtn, strerror(-rtn));
    return res;
  }

  /* "a(ysyssayqqayay)" - apcf_command_t  */ 
  rtn = sd_bus_message_enter_container(m, SD_BUS_TYPE_ARRAY, "(ysyssayqqayay)");
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "::%s Failed to enter container: %d - %s\n", __func__, -rtn, strerror(-rtn));
    return res;
  }
  GATT_LOGI(LOGTAG "::%s client_if:%d, filt_index:%d", __func__, client_if, filter_index);

  for(;;) {
    bool is_valid;
    apcf_command_t filter;
    const char *p_address, *p_uuid, *p_uuid_mask;

    sd_bus_message_enter_container(m, 'r', "ysyssayqqayay");
    
    rtn = sd_bus_message_read( m, "ysyss",  &filter.type,
                                            &p_address,
                                            &filter.addr_type,
                                            &p_uuid,
                                            &p_uuid_mask );
    if( rtn == 0 || rtn < 0 ) {
      break;
    }
    filter.address = std::string(p_address);
    filter.uuid = btapp::Uuid::FromString(p_uuid, &is_valid);
    filter.uuid_mask = btapp::Uuid::FromString(p_uuid_mask, &is_valid);

    READ_SDBUS_ARRAY_TO_VECTOR(m, uint8_t, SD_BUS_TYPE_BYTE, filter.name);

    rtn = sd_bus_message_read( m, "qq",  &filter.company, &filter.company_mask);
    if( rtn < 0 ) {
      GATT_LOGE(LOGTAG "::%s Failed to read parameters: %d - %s\n", __func__, -rtn, strerror(-rtn));
      return res;
    }

    READ_SDBUS_ARRAY_TO_VECTOR(m, uint8_t, SD_BUS_TYPE_BYTE, filter.data);
    READ_SDBUS_ARRAY_TO_VECTOR(m, uint8_t, SD_BUS_TYPE_BYTE, filter.data_mask);
    
    sd_bus_message_exit_container(m);

    GATT_LOGI(LOGTAG "::%s filter.type:%d, filter.address:%d", __func__, filter.type, p_address);

    filters.push_back(filter);
  }
  sd_bus_message_exit_container(m);

  int numFilters = filters.size();
  std::vector<ApcfCommand> apcf_filters;

  for(size_t i = 0; i < numFilters; i++)
  {
    apcf_command_t temp = filters.at(i);
    ApcfCommand temp1;
    temp1.address = str2addr(temp.address);
    temp1.addr_type = temp.addr_type;
    temp1.company = temp.company;
    temp1.data = temp.data;
    temp1.data_mask = temp.data_mask;
    temp1.name = temp.name;
    temp1.type = temp.type;
    temp1.uuid = btAppUuid2bluetoothUuid(temp.uuid);
    temp1.uuid_mask = btAppUuid2bluetoothUuid(temp.uuid_mask);

    apcf_filters.push_back(temp1);
  }

  sGattIf->scanner->ScanFilterAdd(filter_index, apcf_filters,
                                  base::Bind(&scan_filter_cfg_cb, client_if));

  return res;
}

int GattNativeInterfaceV2a :: gattClientScanFilterClearNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error)  {
  int client_if;
  int filt_index;

  int rtn, res;
//
  CHECK_GATT_IF(m);

  rtn = sd_bus_message_read( m, "ii", &client_if, &filt_index);
  res = sd_bus_reply_method_return(m, nullptr);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "::%s Failed to read parameters: %d - %s\n", __func__, -rtn, strerror(-rtn));
  }
  else  {
    GATT_LOGI(LOGTAG "::%s client_if:%d, filt_index%d", __func__, client_if, filt_index);
    sGattIf->scanner->ScanFilterClear(filt_index,
                                    base::Bind(&scan_filter_cfg_cb, client_if));
    GATT_LOGI(LOGTAG "::%s ScanFilterClear() finished!!", __func__); 
  }

  return res;
}

int GattNativeInterfaceV2a :: gattClientScanFilterEnableNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error)  {
  int client_if;
  int enable;

  int rtn, res;

  CHECK_GATT_IF(m);

  rtn = sd_bus_message_read( m, "ii", &client_if, &enable);
  res = sd_bus_reply_method_return(m, nullptr);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "::%s Failed to read parameters: %d - %s\n", __func__, -rtn, strerror(-rtn));
  }
  else  {
    GATT_LOGI(LOGTAG "::%s client_if:%d, enable:%d", __func__, client_if, enable);
    sGattIf->scanner->ScanFilterEnable((bool)enable,
                                     base::Bind(&scan_filter_status_cb, client_if));
  }

  return res;
}

int GattNativeInterfaceV2a :: gattClientConfigureMTUNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error)  {
  int conn_id;
  int mtu;

  int rtn, res;

  CHECK_GATT_IF(m);

  rtn = sd_bus_message_read( m, "ii", &conn_id, &mtu);
  res = sd_bus_reply_method_return(m, nullptr);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "::%s Failed to read parameters: %d - %s\n", __func__, -rtn, strerror(-rtn));
  }
  else  {
    GATT_LOGI(LOGTAG "::%s conn_id:%d, mtu:%d", __func__, conn_id, mtu);
    sGattIf->client->configure_mtu(conn_id, mtu);
  }

  return res;
}

int GattNativeInterfaceV2a :: gattConnectionParameterUpdateNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error)  {
  int client_if;
  string address;
  int min_interval;
  int max_interval;
  int latency;
  int timeout;
  int min_ce_len;
  int max_ce_len;

  const char *p_address;

  int rtn, res;

  CHECK_GATT_IF(m);

  rtn = sd_bus_message_read( m, "isiiiiii", &client_if, &p_address, &min_interval, &max_interval, &latency, &timeout, &min_ce_len, &max_ce_len);
  res = sd_bus_reply_method_return(m, nullptr);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "::%s Failed to read parameters: %d - %s\n", __func__, -rtn, strerror(-rtn));
  }
  else  {
    address = std::string(p_address);
    GATT_LOGI(LOGTAG "::%s client_if:%d, address:%s, min_interval:%d, max_interval:%d, latency:%d, timeout:%d, min_ce_len:%d, max_ce_len:%d",
            __func__, client_if, address.c_str(), min_interval, max_interval, latency, timeout, min_ce_len, max_ce_len);

    sGattIf->client->conn_parameter_update(
        str2addr(address), min_interval, max_interval, latency, timeout);
  }

  return res;
}

int GattNativeInterfaceV2a :: gattClientConfigBatchScanStorageNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error)  {
  int client_if;
  int max_full_reports_percent;
  int max_trunc_reports_percent;
  int notify_threshold_level_percent;

  int rtn, res;

  CHECK_GATT_IF(m);

  rtn = sd_bus_message_read( m, "iiii", &client_if, &max_full_reports_percent, &max_trunc_reports_percent, &notify_threshold_level_percent);
  res = sd_bus_reply_method_return(m, nullptr);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "::%s Failed to read parameters: %d - %s\n", __func__, -rtn, strerror(-rtn));
  }
  else  {
    GATT_LOGI(LOGTAG "::%s client_if:%d, max_full_reports_percent:%d, max_trunc_reports_percent:%d, notify_threshold_level_percent:%d", 
              __func__, client_if, max_full_reports_percent, max_trunc_reports_percent, notify_threshold_level_percent);
    sGattIf->scanner->BatchscanConfigStorage(
      client_if, max_full_reports_percent, max_trunc_reports_percent,
      notify_threshold_level_percent,
      base::Bind(&batchscan_cfg_storage_cb, client_if));
  }

  return res;
}

int GattNativeInterfaceV2a :: gattClientStartBatchScanNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error)  {
  int client_if;
  int scan_mode;
  int scan_interval_unit;
  int scan_window_unit;
  int addr_type;
  int discard_rule;

  int rtn, res;

  CHECK_GATT_IF(m);

  rtn = sd_bus_message_read( m, "iiiiii", &client_if, &scan_mode, &scan_interval_unit, &scan_window_unit, &addr_type, &discard_rule);
  res = sd_bus_reply_method_return(m, nullptr);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "::%s Failed to read parameters: %d - %s\n", __func__, -rtn, strerror(-rtn));
  }
  else  {
    GATT_LOGI(LOGTAG "::%s client_if:%d, scan_mode:%d, scan_interval_unit:%d, scan_window_unit:%d, addr_type:%d, discard_rule:%d",
              __func__, client_if, scan_mode, scan_interval_unit, scan_window_unit, addr_type, discard_rule);
    sGattIf->scanner->BatchscanEnable(
      scan_mode, scan_interval_unit, scan_window_unit, addr_type, discard_rule,
      base::Bind(&batchscan_start_cb, client_if));
  }

  return res;
}

int GattNativeInterfaceV2a :: gattClientStopBatchScanNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error)  {
  int client_if;

  int rtn, res;

  CHECK_GATT_IF(m);

  rtn = sd_bus_message_read( m, "i", &client_if);
  res = sd_bus_reply_method_return(m, nullptr);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "::%s Failed to read parameters: %d - %s\n", __func__, -rtn, strerror(-rtn));
  }
  else  {
    GATT_LOGI(LOGTAG "::%s client_if:%d", __func__, client_if);
    sGattIf->scanner->BatchscanDisable(
      base::Bind(&batchscan_stop_cb, client_if));
  }

  return res;
}

int GattNativeInterfaceV2a :: gattClientReadScanReportsNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error)  {
  int client_if;
  int scan_type;

  int rtn, res;

  CHECK_GATT_IF(m);

  rtn = sd_bus_message_read( m, "ii", &client_if, &scan_type);
  res = sd_bus_reply_method_return(m, nullptr);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "::%s Failed to read parameters: %d - %s\n", __func__, -rtn, strerror(-rtn));
  }
  else  {
    GATT_LOGI(LOGTAG "::%s client_if:%d, scan_type:%d", __func__, client_if, scan_type);
    sGattIf->scanner->BatchscanReadReports(client_if, scan_type);
  }

  return res;
}

/**
 * Native server functions
 */
int GattNativeInterfaceV2a ::  gattServerRegisterAppNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error) {
  btapp::Uuid uuid;

  bool is_valid;
  const char *p_uuid;
  int rtn, res;

  CHECK_GATT_IF(m);

  rtn = sd_bus_message_read( m, "s", &p_uuid);
  res = sd_bus_reply_method_return(m, nullptr);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "::%s Failed to read parameters: %d - %s\n", __func__, -rtn, strerror(-rtn));
    rtn = sd_bus_reply_method_return(m, nullptr);
  }
  else  {
    rtn = sd_bus_reply_method_return(m, nullptr);
    GATT_LOGI(LOGTAG "::%s sd_bus_reply_method_return()", __func__);

    uuid = btapp::Uuid::FromString(p_uuid, &is_valid);
    if( is_valid )  {
      GATT_LOGI(LOGTAG "::%s uuid:%s", __func__, p_uuid);
      sGattIf->server->register_server(btAppUuid2bluetoothUuid(uuid));
    }
  }

  return rtn;
}

int GattNativeInterfaceV2a :: gattServerUnregisterAppNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error)  {
  int serverIf;

  int rtn, res;

  CHECK_GATT_IF(m);

  rtn = sd_bus_message_read( m, "i", &serverIf);
  res = sd_bus_reply_method_return(m, nullptr);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "::%s Failed to read parameters: %d - %s\n", __func__, -rtn, strerror(-rtn));
  }
  else  {
    GATT_LOGI(LOGTAG "::%s serverIf:%d", __func__, serverIf);
    sGattIf->server->unregister_server(serverIf);
  }

  return res;
}

int GattNativeInterfaceV2a :: gattServerConnectNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error)  {
  int server_if;
  string address;
  int is_direct;
  int transport;

  int rtn, res;
  const char *p_address;

  CHECK_GATT_IF(m);

  rtn = sd_bus_message_read( m, "isii", &server_if, &p_address, &is_direct, &transport);
  res = sd_bus_reply_method_return(m, nullptr);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "::%s Failed to read parameters: %d - %s\n", __func__, -rtn, strerror(-rtn));
  }
  else  {
    address = std::string(p_address);
    GATT_LOGI(LOGTAG "::%s server_if:%d, address:%s, is_direct:%d, transport:%d", __func__, server_if, address.c_str(), (bool)is_direct, transport);

    RawAddress bd_addr = str2addr(address);
    sGattIf->server->connect(server_if, bd_addr, (bool)is_direct, transport);
    GATT_LOGI(LOGTAG "::%s finished!!", __func__);
  }

  return res;
}

int GattNativeInterfaceV2a :: gattServerDisconnectNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error)  {
  int serverIf;
  string address;
  int conn_id;

  int rtn, res;
  const char *p_address;

  CHECK_GATT_IF(m);

  rtn = sd_bus_message_read( m, "isi", &serverIf, &p_address, &conn_id);
  res = sd_bus_reply_method_return(m, nullptr);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "::%s Failed to read parameters: %d - %s\n", __func__, -rtn, strerror(-rtn));
  }
  else  {
    address = std::string(p_address);
    GATT_LOGI(LOGTAG "::%s serverIf:%d, address:%s, conn_id:%d", __func__, serverIf, address.c_str(), conn_id);
    sGattIf->server->disconnect(serverIf, str2addr(address), conn_id);
  }

  return res;
}

int GattNativeInterfaceV2a :: gattServerSetPreferredPhyNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error)  {
  int serverIf;
  string address;
  int tx_phy;
  int rx_phy;
  int phy_options;

  int rtn, res;
  const char *p_address;

  CHECK_GATT_IF(m);

  rtn = sd_bus_message_read( m, "isiii", &serverIf, &p_address, &tx_phy, &rx_phy, &phy_options);
  res = sd_bus_reply_method_return(m, nullptr);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "::%s Failed to read parameters: %d - %s\n", __func__, -rtn, strerror(-rtn));
  }
  else  {
    address = std::string(p_address);
    GATT_LOGI(LOGTAG "::%s server_if:%d, address:%s, tx_phy:%d, rx_phy:%d, phy_options:%d", __func__, 
                           serverIf, address.c_str(), tx_phy, rx_phy, phy_options);

    RawAddress bda = str2addr(address);
    sGattIf->server->set_preferred_phy(bda, tx_phy, rx_phy, phy_options);
  }

  return res;
}

int GattNativeInterfaceV2a :: gattServerReadPhyNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error)  {
  int serverIf;
  string address;

  int rtn, res;
  const char *p_address;

  CHECK_GATT_IF(m);

  rtn = sd_bus_message_read( m, "is", &serverIf, &p_address);
  res = sd_bus_reply_method_return(m, nullptr);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "::%s Failed to read parameters: %d - %s\n", __func__, -rtn, strerror(-rtn));
  }
  else  {
    address = std::string(p_address);
    GATT_LOGI(LOGTAG "::%s server_if:%d, address:%s", __func__, serverIf, address.c_str());

    RawAddress bda = str2addr(address);
    sGattIf->server->read_phy(bda, base::Bind(&readServerPhyCb, serverIf, bda));
  }

  return res;
}

int GattNativeInterfaceV2a :: gattServerAddServiceNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error)  {
  int server_if;
  std::vector<gatt_db_element_t> service;

  int rtn, res;

  CHECK_GATT_IF(m);

  /* "i" - client_if */
  rtn = sd_bus_message_read( m, "i", &server_if);
  res = sd_bus_reply_method_return(m, nullptr);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "::%s Failed to read parameters: %d - %s\n", __func__, -rtn, strerror(-rtn));
    return res;
  }

  /* "a(qsiqqqyq)" - gatt_db_element_t  */ 
  rtn = sd_bus_message_enter_container(m, SD_BUS_TYPE_ARRAY, "(qsiqqqyq)");
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "::%s Failed to enter container: %d - %s\n", __func__, -rtn, strerror(-rtn));
    return res;
  }
  GATT_LOGI(LOGTAG "::%s server_if:%d", __func__, server_if);

  for(;;) {
    bool is_valid;
    gatt_db_element_t gatt_db;
    const char *p_uuid;

    sd_bus_message_enter_container(m, 'r', "qsiqqqyq");
    rtn = sd_bus_message_read( m, "qsiqqqyq", &gatt_db.id,
                                              &p_uuid,
                                              &gatt_db.type,
                                              &gatt_db.attribute_handle,
                                              &gatt_db.start_handle,
                                              &gatt_db.end_handle,
                                              &gatt_db.properties,
                                              &gatt_db.permissions);
    if( rtn < 0 ) { 
      GATT_LOGE(LOGTAG "::%s Failed to read gatt_db_element_t's parameters: %d - %s\n", __func__, -rtn, strerror(-rtn));
      break;
    }
    if( rtn == 0 ) {  // End of array
      break;
    }
    sd_bus_message_exit_container(m);

    gatt_db.uuid = btapp::Uuid::FromString(p_uuid, &is_valid);
    
    GATT_LOGI(LOGTAG "::%s id:%d, uuid:%s", __func__, gatt_db.id, p_uuid);

    service.push_back(gatt_db);
  }
  sd_bus_message_exit_container(m);

  if(service.size() > 0)
  {
    std::vector<btgatt_db_element_t> gatt_service;
    for(size_t i = 0; i < service.size(); i++)
    {
      gatt_db_element_t temp = service.at(i);
      btgatt_db_element_t temp1;

      temp1.id = temp.id;
      temp1.type = (bt_gatt_db_attribute_type_t)temp.type;
      temp1.permissions = temp.permissions;
      temp1.properties = temp.properties;
      temp1.attribute_handle = temp.attribute_handle;
      temp1.start_handle = temp.start_handle;
      temp1.end_handle = temp.end_handle;
      temp1.uuid = btAppUuid2bluetoothUuid(temp.uuid);
      gatt_service.push_back(temp1);
    }
    sGattIf->server->add_service(server_if, gatt_service);
  }
  else  {
    GATT_LOGI(LOGTAG "::%s vector<gatt_db_element_t> is empty.", __func__);
  }

  return res;
}

int GattNativeInterfaceV2a :: gattServerStopServiceNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error)  {
  int server_if;
  int svc_handle;

  int rtn, res;

  CHECK_GATT_IF(m);

  rtn = sd_bus_message_read( m, "ii", &server_if, &svc_handle);
  res = sd_bus_reply_method_return(m, nullptr);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "::%s Failed to read parameters: %d - %s\n", __func__, -rtn, strerror(-rtn));
  }
  else  {
    GATT_LOGI(LOGTAG "::%s server_if:%d, svc_handle:%d", __func__, server_if, svc_handle);
    sGattIf->server->stop_service(server_if, svc_handle);
  }

  return res;
}

int GattNativeInterfaceV2a :: gattServerDeleteServiceNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error)  {
  int server_if;
  int svc_handle;

  int rtn, res;

  CHECK_GATT_IF(m);

  rtn = sd_bus_message_read( m, "ii", &server_if, &svc_handle);
  res = sd_bus_reply_method_return(m, nullptr);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "::%s Failed to read parameters: %d - %s\n", __func__, -rtn, strerror(-rtn));
  }
  else  {
    GATT_LOGI(LOGTAG "::%s server_if:%d, svc_handle:%d", __func__, server_if, svc_handle);
    sGattIf->server->delete_service(server_if, svc_handle);
  }

  return res;
}

int GattNativeInterfaceV2a :: gattServerSendIndicationNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error)  {
  int server_if;
  int attr_handle;
  int conn_id;
  std::vector<uint8_t> vect_val;

  int rtn, res;

  CHECK_GATT_IF(m);

  rtn = sd_bus_message_read( m, "iii", &server_if, &attr_handle, &conn_id);
  res = sd_bus_reply_method_return(m, nullptr);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "::%s Failed to read parameters: %d - %s\n", __func__, -rtn, strerror(-rtn));
    return res;
  }

  READ_SDBUS_ARRAY_TO_VECTOR(m, uint8_t, SD_BUS_TYPE_BYTE, vect_val);

  std::stringstream ss1;
  for(auto &value:vect_val)  ss1 << uint32_t(value) << ",";

  GATT_LOGI(LOGTAG "::%s server_if:%d, attr_handle:%d, conn_id:%d, vect_val:%s", 
                  __func__, server_if, attr_handle, conn_id, ss1.str().c_str());
  sGattIf->server->send_indication(server_if, attr_handle, conn_id,
                                   /*confirm*/ 1, std::move(vect_val));

  return res;
}

int GattNativeInterfaceV2a :: gattServerSendNotificationNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error)  {
  int server_if;
  int attr_handle;
  int conn_id;
  std::vector<uint8_t> vect_val;

  int rtn, res;

  CHECK_GATT_IF(m);

  rtn = sd_bus_message_read( m, "iii", &server_if, &attr_handle, &conn_id);
  res = sd_bus_reply_method_return(m, nullptr);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "::%s Failed to read parameters: %d - %s\n", __func__, -rtn, strerror(-rtn));
    return res;
  }

  READ_SDBUS_ARRAY_TO_VECTOR(m, uint8_t, SD_BUS_TYPE_BYTE, vect_val);

  std::stringstream ss1;
  for(auto &value:vect_val)  ss1 << uint32_t(value) << ",";

  GATT_LOGI(LOGTAG "::%s server_if:%d, attr_handle:%d, conn_id:%d, vect_val:%s", 
                  __func__, server_if, attr_handle, conn_id, ss1.str().c_str());
  sGattIf->server->send_indication(server_if, attr_handle, conn_id,
                                   /*confirm*/ 0, std::move(vect_val));

  return res;
}

int GattNativeInterfaceV2a :: gattServerSendResponseNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error)  {
  int server_if;
  int conn_id;
  int trans_id;
  int status;
  int handle;
  int offset;
  std::vector<uint8_t> vect_val;
  int auth_req;

  int rtn, res;

  CHECK_GATT_IF(m);

  rtn = sd_bus_message_read( m, "iiiiii", &server_if, &conn_id, &trans_id, &status, &handle, &offset);
  res = sd_bus_reply_method_return(m, nullptr);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "::%s Failed to read parameters: %d - %s\n", __func__, -rtn, strerror(-rtn));
    return res;
  }

  READ_SDBUS_ARRAY_TO_VECTOR(m, uint8_t, SD_BUS_TYPE_BYTE, vect_val);

  rtn = sd_bus_message_read( m, "i", &auth_req);
  res = sd_bus_reply_method_return(m, nullptr);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "::%s Failed to read parameters: %d - %s\n", __func__, -rtn, strerror(-rtn));
    return res;
  }

  std::stringstream ss1;
  for(auto &value:vect_val)  ss1 << uint32_t(value) << ",";

  GATT_LOGI(LOGTAG "::%s server_if:%d, conn_id:%d, trans_id:%d, status:%d, handle:%d, offset:%d, vect_val:%s, auth_req:%d", 
                  __func__, server_if, conn_id, trans_id, status, handle, offset, ss1.str().c_str(), auth_req);

  btgatt_response_t response;

  response.attr_value.handle = handle;
  response.attr_value.auth_req = auth_req;
  response.attr_value.offset = offset;
  response.attr_value.len = 0;

  if (vect_val.size() > 0) {
    if (vect_val.size() < BTGATT_MAX_ATTR_LEN) {
      response.attr_value.len = (uint16_t)vect_val.size();
    } else {
      response.attr_value.len = BTGATT_MAX_ATTR_LEN;
    }
    uint8_t *data = vect_val.data();
    std::memcpy(response.attr_value.value, data, response.attr_value.len);
  }

  sGattIf->server->send_response(conn_id, trans_id, status, response);

  return res;
}

int GattNativeInterfaceV2a :: startAdvertisingSetNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error)  {
  advertise_parameters_t params;
  std::vector<uint8_t> adv_data;
  std::vector<uint8_t> scan_resp;
  periodic_advertising_parameters_t periodic_params;
  std::vector<uint8_t> periodic_data;
  int duration;
  int maxExtAdvEvents;
  int reg_id;

  /* signature : quuyiyyyayayyqqqayiii  */
  int rtn, res;

  /* "quuyiyyy" - advertise_parameters_t  */ 
  int tx_power;
  res = sd_bus_reply_method_return(m, nullptr);
  rtn = sd_bus_message_read( m, "quuyiyyy",   &params.advertising_event_properties,
                                              &params.min_interval,
                                              &params.max_interval,
                                              &params.channel_map,
                                              &tx_power,
                                              &params.primary_advertising_phy,
                                              &params.secondary_advertising_phy,
                                              &params.scan_request_notification_enable);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "::%s Failed to read parameters: %d - %s\n", __func__, -rtn, strerror(-rtn));
    return res;
  }
  params.tx_power = (int8_t)tx_power;
  GATT_LOGI(LOGTAG "::%s advertising_event_properties:%d primary_advertising_phy:%d ", __func__, 
                                  params.advertising_event_properties, params.primary_advertising_phy);

  /* vector : adv_data, scan_resp */
  READ_SDBUS_ARRAY_TO_VECTOR(m, uint8_t, SD_BUS_TYPE_BYTE, adv_data);
  READ_SDBUS_ARRAY_TO_VECTOR(m, uint8_t, SD_BUS_TYPE_BYTE, scan_resp);

  /* "yqqq" - periodic_advertising_parameters_t  */ 
  rtn = sd_bus_message_read( m, "yqqq",   &periodic_params.enable,
                                          &periodic_params.min_interval,
                                          &periodic_params.max_interval,
                                          &periodic_params.periodic_advertising_properties);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "::%s Failed to read parameters: %d - %s\n", __func__, -rtn, strerror(-rtn));
    return res;
  }
  GATT_LOGI(LOGTAG "::%s enable:%d, periodic_advertising_properties:%d ", __func__, 
                                 periodic_params.enable, periodic_params.periodic_advertising_properties); 

  /* vector : periodic_data */
  READ_SDBUS_ARRAY_TO_VECTOR(m, uint8_t, SD_BUS_TYPE_BYTE, periodic_data);

  /* "i" - duration, maxExtAdvEvents, reg_id */
  rtn = sd_bus_message_read( m, "iii", &duration, &maxExtAdvEvents, &reg_id);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "::%s Failed to read parameters: %d - %s\n", __func__, -rtn, strerror(-rtn));
    return res;
  }
  GATT_LOGI(LOGTAG "::%s duration:%d, maxExtAdvEvents:%d, reg_id:%d ", __func__, duration, maxExtAdvEvents, reg_id );

  PeriodicAdvertisingParameters periodicParams;
  AdvertiseParameters adv_params;

  periodicParams.enable = periodic_params.enable;
  periodicParams.max_interval = periodic_params.max_interval;
  periodicParams.min_interval = periodic_params.min_interval;
  periodicParams.periodic_advertising_properties = periodic_params.periodic_advertising_properties;

  adv_params.advertising_event_properties = params.advertising_event_properties;
  adv_params.channel_map = params.channel_map;
  adv_params.max_interval = params.max_interval;
  adv_params.min_interval = params.min_interval;
  adv_params.primary_advertising_phy = params.primary_advertising_phy;
  adv_params.scan_request_notification_enable = params.scan_request_notification_enable;
  adv_params.secondary_advertising_phy = params.secondary_advertising_phy;
  adv_params.tx_power = params.tx_power;

  sGattIf->advertiser->StartAdvertisingSet(
      base::Bind(&ble_advertising_set_started_cb, reg_id), adv_params, adv_data,
      scan_resp, periodicParams, periodic_data, duration,
      maxExtAdvEvents, base::Bind(ble_advertising_set_timeout_cb));
  GATT_LOGD(LOGTAG "::%s StartAdvertisingSet() finished!!!", __func__);

  return res;
}

int GattNativeInterfaceV2a :: stopAdvertisingSetNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error)  {
  int advertiser_id;

  int rtn, res;

  CHECK_GATT_IF(m);

  rtn = sd_bus_message_read( m, "i", &advertiser_id);
  res = sd_bus_reply_method_return(m, nullptr);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "::%s Failed to read parameters: %d - %s\n", __func__, -rtn, strerror(-rtn));
  }
  else  {
    GATT_LOGI(LOGTAG "::%s advertiser_id:%d", __func__, advertiser_id);
    sGattIf->advertiser->Unregister(advertiser_id);
  }

  return res;
}

int GattNativeInterfaceV2a :: enableAdvertisingSetNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error)  {
  int advertiser_id;
  int enable;
  int duration;
  int maxExtAdvEvents;

  int rtn, res;

  CHECK_GATT_IF(m);

  rtn = sd_bus_message_read( m, "iiii", &advertiser_id, &enable, &duration, &maxExtAdvEvents);
  res = sd_bus_reply_method_return(m, nullptr);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "::%s Failed to read parameters: %d - %s\n", __func__, -rtn, strerror(-rtn));
  }
  else  {
    GATT_LOGI(LOGTAG "::%s advertiser_id:%d, enable:%d, duration:%d, maxExtAdvEvents:%d", 
              __func__, advertiser_id, enable, duration, maxExtAdvEvents);
    sGattIf->advertiser->Enable(advertiser_id, (bool)enable,
                              base::Bind(&ble_advertising_set_enable_Cb, advertiser_id, (bool)enable),
                              duration, maxExtAdvEvents,
                              base::Bind(&ble_advertising_set_enable_Cb, advertiser_id, false));
  }

  return res;
}

int GattNativeInterfaceV2a :: setAdvertisingDataNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error)  {
  int advertiser_id;
  std::vector<uint8_t> data;

  int rtn, res;

  CHECK_GATT_IF(m);

  rtn = sd_bus_message_read( m, "i", &advertiser_id);
  res = sd_bus_reply_method_return(m, nullptr);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "::%s Failed to read parameters: %d - %s\n", __func__, -rtn, strerror(-rtn));
    return res;
  }

  READ_SDBUS_ARRAY_TO_VECTOR(m, uint8_t, SD_BUS_TYPE_BYTE, data);

  std::stringstream ss1;
  for(auto &value:data)  ss1 << uint32_t(value) << ",";

  GATT_LOGI(LOGTAG "::%s advertiser_id:%d, data:%s", 
                  __func__, advertiser_id, ss1.str().c_str());
  sGattIf->advertiser->SetData(
      advertiser_id, false, data,
      base::Bind(&onSetAdvertisingData, advertiser_id));

  return res;
}

int GattNativeInterfaceV2a :: setScanResponseDataNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error)  {
  int advertiser_id;
  std::vector<uint8_t> data;

  int rtn, res;

  CHECK_GATT_IF(m);

  rtn = sd_bus_message_read( m, "i", &advertiser_id);
  res = sd_bus_reply_method_return(m, nullptr);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "::%s Failed to read parameters: %d - %s\n", __func__, -rtn, strerror(-rtn));
    return res;
  }

  READ_SDBUS_ARRAY_TO_VECTOR(m, uint8_t, SD_BUS_TYPE_BYTE, data);

  std::stringstream ss1;
  for(auto &value:data)  ss1 << uint32_t(value) << ",";

  GATT_LOGI(LOGTAG "::%s advertiser_id:%d, data:%s", 
                  __func__, advertiser_id, ss1.str().c_str());
  sGattIf->advertiser->SetData(
      advertiser_id, true, data,
      base::Bind(&onSetScanResponseData, advertiser_id));

  return res;
}

int GattNativeInterfaceV2a :: setAdvertisingParametersNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error)  {
  int advertiser_id;
  advertise_parameters_t params;

  int rtn, res;

  CHECK_GATT_IF(m);

  /* "i" - advertiser_id */
  rtn = sd_bus_message_read( m, "i", &advertiser_id);
  res = sd_bus_reply_method_return(m, nullptr);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "::%s Failed to read parameters: %d - %s\n", __func__, -rtn, strerror(-rtn));
    return res;
  }

  int tx_power;
  /* "quuyiyyy" - advertise_parameters_t  */ 
  rtn = sd_bus_message_read( m, "quuyiyyy",   &params.advertising_event_properties,
                                              &params.min_interval,
                                              &params.max_interval,
                                              &params.channel_map,
                                              &tx_power,
                                              &params.primary_advertising_phy,
                                              &params.secondary_advertising_phy,
                                              &params.scan_request_notification_enable);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "::%s Failed to read parameters: %d - %s\n", __func__, -rtn, strerror(-rtn));
    return res;
  }
  params.tx_power = (int8_t)tx_power;
  GATT_LOGI(LOGTAG "::%s advertising_event_properties:%d primary_advertising_phy:%d ", __func__, 
                                  params.advertising_event_properties, params.primary_advertising_phy);

  AdvertiseParameters adv_params;

  adv_params.advertising_event_properties = params.advertising_event_properties;
  adv_params.channel_map = params.channel_map;
  adv_params.max_interval = params.max_interval;
  adv_params.min_interval = params.min_interval;
  adv_params.primary_advertising_phy = params.primary_advertising_phy;
  adv_params.scan_request_notification_enable = params.scan_request_notification_enable;
  adv_params.secondary_advertising_phy = params.secondary_advertising_phy;
  adv_params.tx_power = params.tx_power;

  sGattIf->advertiser->SetParameters(
      advertiser_id, adv_params,
      base::Bind(&ble_advertising_parameters_updated_cb, advertiser_id));

  return res;  
}

int GattNativeInterfaceV2a :: setPeriodicAdvertisingParametersNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error)  {
  int advertiser_id;
  periodic_advertising_parameters_t periodic_params;

  int rtn, res;

  CHECK_GATT_IF(m);

  /* "i" - advertiser_id */
  rtn = sd_bus_message_read( m, "i", &advertiser_id);
  res = sd_bus_reply_method_return(m, nullptr);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "::%s Failed to read parameters: %d - %s\n", __func__, -rtn, strerror(-rtn));
    return res;
  }

  /* "yqqq" - periodic_advertising_parameters_t  */ 
  rtn = sd_bus_message_read( m, "yqqq",   &periodic_params.enable,
                                          &periodic_params.min_interval,
                                          &periodic_params.max_interval,
                                          &periodic_params.periodic_advertising_properties);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "::%s Failed to read parameters: %d - %s\n", __func__, -rtn, strerror(-rtn));
    return res;
  }
  GATT_LOGI(LOGTAG "::%s advertiser_id:%d, enable:%d, periodic_advertising_properties:%d ", __func__, 
                                 advertiser_id, periodic_params.enable, periodic_params.periodic_advertising_properties); 


  PeriodicAdvertisingParameters periodicParams;

  periodicParams.enable = periodic_params.enable;
  periodicParams.max_interval = periodic_params.max_interval;
  periodicParams.min_interval = periodic_params.min_interval;
  periodicParams.periodic_advertising_properties = periodic_params.periodic_advertising_properties;

  sGattIf->advertiser->SetPeriodicAdvertisingParameters(
      advertiser_id, periodicParams,
      base::Bind(&onSetPeriodicAdvertisingParameters, advertiser_id));

  return res;
}

int GattNativeInterfaceV2a :: setPeriodicAdvertisingDataNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error)  {
  int advertiser_id;
  std::vector<uint8_t> data;

  int rtn, res;

  CHECK_GATT_IF(m);

  rtn = sd_bus_message_read( m, "i", &advertiser_id);
  res = sd_bus_reply_method_return(m, nullptr);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "::%s Failed to read parameters: %d - %s\n", __func__, -rtn, strerror(-rtn));
    return res;
  }

  READ_SDBUS_ARRAY_TO_VECTOR(m, uint8_t, SD_BUS_TYPE_BYTE, data);

  std::stringstream ss1;
  for(auto &value:data)  ss1 << uint32_t(value) << ",";

  GATT_LOGI(LOGTAG "::%s advertiser_id:%d, data:%s", 
                  __func__, advertiser_id, ss1.str().c_str());
  sGattIf->advertiser->SetPeriodicAdvertisingData(
      advertiser_id, data,
      base::Bind(&onSetPeriodicAdvertisingData, advertiser_id));

  return res;
}

int GattNativeInterfaceV2a :: setPeriodicAdvertisingEnableNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error)  {
  int advertiser_id;
  int enable;

  int rtn, res;

  CHECK_GATT_IF(m);

  rtn = sd_bus_message_read( m, "ii", &advertiser_id, &enable);
  res = sd_bus_reply_method_return(m, nullptr);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "::%s Failed to read parameters: %d - %s\n", __func__, -rtn, strerror(-rtn));
  }
  else  {
    GATT_LOGI(LOGTAG "::%s advertiser_id:%d, enable:%d", __func__, advertiser_id, enable);
    sGattIf->advertiser->SetPeriodicAdvertisingEnable(
      advertiser_id, (bool)enable,
      base::Bind(&ble_periodic_advertising_set_enable_Cb, advertiser_id, (bool)enable));
  }

  return res;
}

int GattNativeInterfaceV2a :: startSyncNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error)  {
  int sid;
  string address;
  int skip;
  int timeout;
  int reg_id;

  int rtn, res;
  const char *p_address;

  CHECK_GATT_IF(m);

  rtn = sd_bus_message_read( m, "isiii", &sid, &p_address, &skip, &timeout, &reg_id);
  res = sd_bus_reply_method_return(m, nullptr);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "::%s Failed to read parameters: %d - %s\n", __func__, -rtn, strerror(-rtn));
  }
  else  {
    address = std::string(p_address);
    GATT_LOGI(LOGTAG "::%s sid:%d, address:%s, skip:%d, timeout:%d, reg_id:%d", __func__, 
                           sid, address.c_str(), skip, timeout, reg_id);

    sGattIf->scanner->StartSync(sid, str2addr(address), skip, timeout,
                              base::Bind(&onSyncStarted, reg_id),
                              base::Bind(&onSyncReport),
                              base::Bind(&onSyncLost));
  }

  return res;
}

int GattNativeInterfaceV2a :: stopSyncNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error)  {
  int sync_handle;

  int rtn, res;

  CHECK_GATT_IF(m);

  rtn = sd_bus_message_read( m, "i", &sync_handle);
  res = sd_bus_reply_method_return(m, nullptr);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "::%s Failed to read parameters: %d - %s\n", __func__, -rtn, strerror(-rtn));
  }
  else  {
    GATT_LOGI(LOGTAG "::%s sync_handle:%d", __func__, sync_handle);
    sGattIf->scanner->StopSync(sync_handle);
  }

  return res;
}

int GattNativeInterfaceV2a :: gattTestNative(sd_bus_message *m, void *userdata, sd_bus_error *ret_error)  {
  int command;
  btapp::Uuid uuid;
  string bda1;
  int p1;
  int p2;
  int p3;
  int p4;
  int p5;

  int rtn, res;
  bool is_valid;
  const char *p_uuid;
  const char *p_address;

  CHECK_GATT_IF(m);

  rtn = sd_bus_message_read( m, "issiiiii", &command, &p_uuid, &p_address, &p1, &p2, &p3, &p4, &p5);
  res = sd_bus_reply_method_return(m, nullptr);
  if( rtn < 0 ) {
    GATT_LOGE(LOGTAG "::%s Failed to read parameters: %d - %s\n", __func__, -rtn, strerror(-rtn));
    return res;
  }

  bda1 = std::string(p_address);
  uuid = btapp::Uuid::FromString(p_uuid, &is_valid);
  GATT_LOGI(LOGTAG "::%s command:%d, uuid:%s, address:%s, p1:%d, p2:%d, p3:%d, p4:%d, p5:%d", __func__, 
                           command, p_uuid, p_address, p1, p2, p3, p4, p5);

  bluetooth::Uuid uuid1 = btAppUuid2bluetoothUuid(uuid);
  RawAddress bt_bda1 = str2addr(bda1);

  btgatt_test_params_t params;
  params.bda1 = &bt_bda1;
  params.uuid1 = &uuid1;
  params.u1 = p1;
  params.u2 = p2;
  params.u3 = p3;
  params.u4 = p4;
  params.u5 = p5;
  sGattIf->client->test_command(command, params);

  return res;
}
}
