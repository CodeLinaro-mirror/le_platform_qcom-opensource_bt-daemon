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


#include <iostream>
#include <iomanip>
#include <core/dbus/announcer.h>
#include <core/dbus/asio/executor.h>
#include <core/dbus/resolver.h>
#include <core/dbus/object.h>
#include <core/dbus/property.h>
#include <core/dbus/service.h>
#include <core/dbus/interfaces/properties.h>

#include <core/dbus/asio/executor.h>

#include <sys/types.h>
#include <signal.h>
#include <unistd.h>

#include "hid_audio_app.h"

using namespace std;
using namespace qualcomm;


#define MAX_DEVICE		4


class HIDAudioDevice {
protected:
	typedef map<int, string> ReportIds;
	ReportIds report_ids;

public:
	ReportIds get_report_ids(void) { return report_ids; }
};


class QualcommSmartRemote : public HIDAudioDevice {
public:
	enum ReportId { CONSUMER = 1, KEYBOARD = 2, VOICE = 0x1e};

	QualcommSmartRemote() {
		report_ids[CONSUMER] = "ConsumerButton";
		report_ids[KEYBOARD] = "KeyboardButton";
		report_ids[VOICE] = "VoiceAudio";
	}
};


class KakaoRemote : public HIDAudioDevice {
public:
	enum ReportId { BUTTON = 3, VOICE = 0x5a};

	KakaoRemote() {
		report_ids[BUTTON] = "Button";
		report_ids[VOICE] = "VoiceAudio";
	}
};





class HIDAudioApp : public HIDService {
private:
	QualcommSmartRemote qc_remote;
	KakaoRemote kakao_remote;
	typedef vector<HIDAudioDevice *> HidAudioDeviceList;
	HidAudioDeviceList supported_devices;

	string get_report_name(int id) {
		string report_name = "Hid";

		for (HidAudioDeviceList::iterator it = supported_devices.begin(); it != supported_devices.end(); it++) {
			auto report_id = (*it)->get_report_ids();
			auto name = report_id.find(id);
			if (name != report_id.end()) {
				report_name = name->second;
				break;
			}
		}

		return report_name;
	}

	string get_report_string(uint8_t *data, int size) {
		string report_str;

		for (int i = 0; i < size; ++i) {
			stringstream ss;
			ss << std::uppercase << std::setfill('0') << std::setw(2) << std::hex << data[i];
			report_str.append(ss.str());
		}

		return report_str;
	}

public:
	HIDAudioApp(const dbus::Bus::Ptr &bus, string path) : HIDService(bus, path) { 
		supported_devices.push_back(&qc_remote);
		supported_devices.push_back(&kakao_remote);
	}

protected:
	virtual void raw_report_handler(int report_id, uint8_t *data, int size) {
		string report_name = get_report_name(report_id);
		string report_string = get_report_string(data, size);

		if (report_id < 0) {
			cout << "RawReport (" << size << ") = [" << report_string << "]" << endl;
		} else {
			cout << "RawReport (" << size << ", id=" << report_id << ") = [" << report_string << "]" << endl;
		}
	}

};


int main (int argc, char *argv[])
{
	auto bus = std::make_shared<dbus::Bus>(dbus::WellKnownBus::system);
	bus->install_executor(core::dbus::asio::make_executor(bus));

	thread t {bind(&dbus::Bus::run, bus)};
		
	auto bluez_media_if = dbus::resolve_service_on_bus<qualcomm::IBluezMediaService, qualcomm::BluezMediaServiceStub>(bus);

	vector<qualcomm::HIDService::Ptr> hid_audio_apps;

	for (int i = 0; i < MAX_DEVICE; ++i) {
		string path = string("/com/qualcomm/hid_audio_app_").append(to_string(i));
		qualcomm::HIDService::Ptr svc = dbus::announce_service_on_bus<qualcomm::IHIDService, HIDAudioApp>(bus, path);
		hid_audio_apps.push_back(svc);
	}

	for (int i = 0; i < hid_audio_apps.size(); ++i)
		bluez_media_if->register_media_app(hid_audio_apps[i]->get_property());

//	bus->run();
	
//	sleep(100);
	sigset_t signal_set;
	sigemptyset(&signal_set);
	sigaddset(&signal_set, SIGINT);

	int sig;
	sigwait(&signal_set, &sig);

	bus->stop();


	return(0);
}

