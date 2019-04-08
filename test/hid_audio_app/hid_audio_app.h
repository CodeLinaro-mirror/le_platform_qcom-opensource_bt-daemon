/*
 * Copyright (c) 2013-2018, The Linux Foundation. All rights reserved.
 * Not a contribution.
 *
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
#ifndef __HID_AUDIO_APP_H
#define __HID_AUDIO_APP_H

#include <core/dbus/service.h>
#include <core/dbus/skeleton.h>
#include <core/dbus/stub.h>
#include "bluezservice.h"

using namespace std;


#define QCOM_SERVICE_NAME		"com.qualcomm"
#define QCOM_INTERFACE_NAME		QCOM_SERVICE_NAME ".HOGP1"
#define QCOM_OBJECT_PATH		"/com/qualcomm/hogp"
#define UUID_MEDIA_APP_HOGP		"00001812-0000-1000-8000-00805F9B34fb"
#define MAX_REMOTE_DEVICES		4


namespace qualcomm {

class IHIDService {
public:
	struct Properties {
		struct UUID {
			inline static string name() { return "UUID"; }
			typedef IHIDService Interface;
			typedef string ValueType;
			static const bool readable = true;
			static const bool writable = false;
		};
		
		struct DeviceConnected {
			inline static string name() { return "DeviceConnected"; }
			typedef IHIDService Interface;
			typedef bool ValueType;
			static const bool readable = true;
			static const bool writable = true;
		};

		struct MTU {
			inline static string name() { return "MTU"; }
			typedef IHIDService Interface;
			typedef int16_t ValueType;
			static const bool readable = true;
			static const bool writable = true;
		};

		struct Latency {
			inline static string name() { return "Latency"; }
			typedef IHIDService Interface;
			typedef int16_t ValueType;
			static const bool readable = true;
			static const bool writable = true;
		};

		struct Inteval {
			inline static string name() { return "Interval"; }
			typedef IHIDService Interface;
			typedef int16_t ValueType;
			static const bool readable = true;
			static const bool writable = true;
		};

		struct Timeout {
			inline static string name() { return "Timeout"; }
			typedef IHIDService Interface;
			typedef int16_t ValueType;
			static const bool readable = true;
			static const bool writable = true;
		};

/*		struct Device {
			inline static string name() { return "Device"; }
			typedef IHIDService Interface;
			typedef dbus::types::ObjectPath ValueType;
			static const bool readable = true;
			static const bool writable = true;
		};*/
	};

	struct HOGP1 {
		struct RawReport {
			inline static string name() { return "RawReport"; }
			inline static const chrono::milliseconds default_timeout() { return chrono::seconds{1}; }
			typedef IHIDService Interface;
		};
	};

public:
//	virtual void raw_report(uint8_t *rpt, uint16_t len, bool flag_report_id) = 0;
};



class HIDServiceSkeleton : public dbus::Skeleton<IHIDService> {
public:
	HIDServiceSkeleton(const dbus::Bus::Ptr &bus, string path) : dbus::Skeleton<IHIDService>(bus),
		object(access_service()->add_object_for_path(dbus::types::ObjectPath(path))) {  
	}

	~HIDServiceSkeleton() noexcept = default;

private:
	void handle_raw_report(const dbus::Message::Ptr &msg) {
		uint8_t *rpt;
		uint16_t len;
		bool flag_report_id;

//		auto reader = msg->reader().pop_array();
//		reader.ope
//		dbus::ArgumentType::array
		
//		raw_report(rpt, len, flag_report_id);
	}

protected:
	dbus::Object::Ptr object;
};



class HIDService : public HIDServiceSkeleton {
private:
	shared_ptr<dbus::Property<Properties::UUID>> uuid;
	shared_ptr<dbus::Property<Properties::DeviceConnected>> connected;
	shared_ptr<dbus::Property<Properties::Latency>> latency;
	shared_ptr<dbus::Property<Properties::MTU>> mtu;
	shared_ptr<dbus::Property<Properties::Inteval>> interval;
	shared_ptr<dbus::Property<Properties::Timeout>> timeout;
//	shared_ptr<dbus::Property<Properties::Device>> device;
	string _obj_path;
	 
protected:
	virtual void raw_report_handler(int report_id, uint8_t *data, int size) {
	}

public:
    typedef std::shared_ptr<HIDService> Ptr;


	HIDService(const dbus::Bus::Ptr &bus, string path) : HIDServiceSkeleton(bus, path) { 
		uuid		= object->get_property<Properties::UUID>();
		connected	= object->get_property<Properties::DeviceConnected>();
		mtu			= object->get_property<Properties::MTU>();
		latency		= object->get_property<Properties::Latency>();
		interval	= object->get_property<Properties::Inteval>();
		timeout		= object->get_property<Properties::Timeout>();
//		device		= object->get_property<Properties::Device>();

		_obj_path	= path;
/*		uuid->set(UUID_MEDIA_APP_HOGP);
		connected->set(false);
		mtu->set(20);
		latency->set(100);
		interval->set(15);
		timeout->set(600);
		device->set(core::dbus::types::ObjectPath{""});*/
	}

	pair<dbus::types::ObjectPath, map<string, dbus::types::Variant>> get_property(void) {
		pair<dbus::types::ObjectPath, map<string, dbus::types::Variant>> parm;
		map<string, dbus::types::Variant> properties;
		
		/*properties["UUID"]				= dbus::types::Variant().encode<string>(uuid->get());
		properties["DeviceConnected"]	= dbus::types::Variant().encode<bool>(connected->get());
		properties["MTU"]				= dbus::types::Variant().encode<uint16_t>(mtu->get());
		properties["Latency"]			= dbus::types::Variant().encode<uint16_t>(latency->get());
		properties["Interval"]			= dbus::types::Variant().encode<uint16_t>(interval->get());
		properties["Timeout"]			= dbus::types::Variant().encode<uint16_t>(timeout->get());
		properties["Device"]			= dbus::types::Variant().encode<dbus::types::ObjectPath>(device->get());
*/
		
		properties["UUID"]				= dbus::types::Variant().encode<string>(UUID_MEDIA_APP_HOGP);
		properties["DeviceConnected"]	= dbus::types::Variant().encode<bool>(false);
		properties["MTU"]				= dbus::types::Variant().encode<int16_t>(20);
		properties["Latency"]			= dbus::types::Variant().encode<int16_t>(100);
		properties["Interval"]			= dbus::types::Variant().encode<int16_t>(15);
		properties["Timeout"]			= dbus::types::Variant().encode<int16_t>(600);
		properties["Device"]			= dbus::types::Variant().encode<dbus::types::ObjectPath>(core::dbus::types::ObjectPath{""});

		parm.first = dbus::types::ObjectPath{_obj_path};
		parm.second = properties;
		
		return parm;
	}

	void raw_report(uint8_t *rpt, uint16_t len, bool flag_report_id) {
		uint8_t report_id = 0;
		uint8_t *data;
		int report_size;
		if (flag_report_id) {
			report_id = rpt[0];
			data = &rpt[1];
			report_size = len - 1;
		} else {
			data = rpt;
			report_size = len;
		}

		raw_report_handler(report_id, data, report_size);
	}

};

}


namespace core
{
namespace dbus
{
namespace traits
{
template<>
struct Service<qualcomm::IHIDService>
{
    inline static const std::string& interface_name() {
        static const std::string s { QCOM_SERVICE_NAME };
        return s;
    }
};

template<>
struct Service<qualcomm::IHIDService::HOGP1>
{
    inline static const std::string& interface_name() {
        static const std::string s { QCOM_INTERFACE_NAME };
        return s;
    }
};

}
}
}



#endif
