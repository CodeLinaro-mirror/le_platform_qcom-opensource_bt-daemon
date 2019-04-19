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

#ifndef __BLUEZ_SERVICE_H
#define __BLUEZ_SERVICE_H

#include <core/dbus/service.h>
#include <core/dbus/skeleton.h>
#include <core/dbus/stub.h>

using namespace std;

namespace dbus = core::dbus;


#define BLUEZ_SERVICE_NAME		"org.bluez"
#define BLUEZ_OBJECT_PATH		"/org/bluez/hci0"
#define BLUEZ_MEDIA_INTERFACE	BLUEZ_SERVICE_NAME ".Media1"


namespace qualcomm
{

class IBluezMediaService
{
protected:
public:
	struct RegisterEndpoint {
		typedef IBluezMediaService Interface;

		inline static const string &name() {
			static const string s { "RegisterEndpoint" };
			return s;
		}

		inline static const chrono::milliseconds default_timeout() {
			return chrono::seconds {1};
		}
	};

	struct RegisterPlayer {
		typedef IBluezMediaService Interface;

		inline static const string &name() {
			static const string s { "RegisterPlayer" };
			return s;
		}

		inline static const chrono::milliseconds default_timeout() {
			return chrono::seconds {1};
		}
	};

	struct UnregisterEndpoint {
		typedef IBluezMediaService Interface;

		inline static const string &name() {
			static const string s { "UnregisterEndpoint" };
			return s;
		}

		inline static const chrono::milliseconds default_timeout() {
			return chrono::seconds {1};
		}
	};

	struct UnregisterPlayer {
		typedef IBluezMediaService Interface;

		inline static const string &name() {
			static const string s { "UnregisterPlayer" };
			return s;
		}

		inline static const chrono::milliseconds default_timeout() {
			return chrono::seconds {1};
		}
	};
	
	struct RegisterMediaApp {
		typedef IBluezMediaService Interface;

		inline static const string &name() {
			static const string s { "RegisterMediaApp" };
			return s;
		}

		inline static const chrono::milliseconds default_timeout() {
			return chrono::seconds {1};
		}
	};

	struct UnregisterMediaApp {
		typedef IBluezMediaService Interface;

		inline static const string &name() {
			static const string s { "UnregisterMediaApp" };
			return s;
		}

		inline static const chrono::milliseconds default_timeout() {
			return chrono::seconds {1};
		}
	};

public:
	virtual ~IBluezMediaService() = default;

	virtual void register_endpoint(pair<dbus::types::ObjectPath, map<string,  dbus::types::Variant>> v) = 0;
	virtual void register_player(pair<dbus::types::ObjectPath, map<string,  dbus::types::Variant>> v) = 0;
	virtual void register_media_app(pair<dbus::types::ObjectPath, map<string,  dbus::types::Variant>> v) = 0;
	virtual int unregister_endpoint() = 0;
	virtual int unregister_player() = 0;
	virtual int unregister_media_app() = 0;
};
}

namespace core
{
namespace dbus
{
namespace traits
{
template<>
struct Service<qualcomm::IBluezMediaService>
{
	inline static const string &interface_name() {
		static const string s { BLUEZ_MEDIA_INTERFACE };
		return s;
	}
};
}
}
}


namespace qualcomm
{
class BluezMediaServiceStub : public dbus::Stub<IBluezMediaService>
{
public:
	typedef std::shared_ptr<BluezMediaServiceStub> Ptr;

	BluezMediaServiceStub(const dbus::Bus::Ptr &bus) 
	: dbus::Stub<qualcomm::IBluezMediaService>(bus),
		object(dbus::Service::use_service(bus, BLUEZ_SERVICE_NAME)->object_for_path(dbus::types::ObjectPath(BLUEZ_OBJECT_PATH))) {
	}

	~BluezMediaServiceStub() noexcept = default;

	void register_endpoint(pair<dbus::types::ObjectPath, map<string, dbus::types::Variant>> arg) {
		auto result = object->invoke_method_synchronously<IBluezMediaService::RegisterEndpoint, void, pair<dbus::types::ObjectPath, map<string, dbus::types::Variant>>>(arg);
		if (result.is_error())
			throw runtime_error(result.error().print());
	}

	void register_player(pair<dbus::types::ObjectPath, map<string, dbus::types::Variant>> arg) {
		auto result = object->invoke_method_synchronously<IBluezMediaService::RegisterPlayer, void, pair<dbus::types::ObjectPath, map<string, dbus::types::Variant>>>(arg);
		if (result.is_error())
			throw runtime_error(result.error().print());
	} 

	void register_media_app(pair<dbus::types::ObjectPath, map<string, dbus::types::Variant>> arg) {
		auto result = object->invoke_method_synchronously<IBluezMediaService::RegisterMediaApp, void, pair<dbus::types::ObjectPath, map<string, dbus::types::Variant>>>(arg);
		if (result.is_error()) {
			cout << "Uhhhhh!!!!" << endl;
			throw runtime_error(result.error().print());
		}
	} 

	int unregister_endpoint() {
		return 0;
	}

	int unregister_player() {
		return 0;
	}

	int unregister_media_app() {
		return 0;
	}

private:
	dbus::Object::Ptr object;
};


}


#endif
