// Multi-threaded Light Bulb example (target LightbulbThreads).
//
// Replaces Applications/Lightbulb/App.c; uses Applications/Main.c and
// Applications/Lightbulb/DB.c unchanged. A worker thread toggles the
// light bulb every second: it only calls HAPPlatformRunLoopScheduleCallback,
// the callback runs on the run loop thread, changes the state and calls
// HAPAccessoryServerRaiseEvent. All other state is accessed only on the
// run loop thread, so no locks are needed.
// Check: events (light toggling) visible in the Home app; no reports from
// Thread Sanitizer (build with ENABLE_THREAD_SANITIZER=YES).
// The state is not persisted (unlike App.c).

#include "App.h"
#include "DB.h"

#include "HAP.h"
#include "HAPPlatformRunLoop+Init.h"

#include <chrono>
#include <cstdint>
#include <stop_token>
#include <thread>

namespace {

constexpr auto kToggleInterval = std::chrono::seconds(1);

// Accessed only on the run loop thread.
struct {
	bool lightBulbOn;
	HAPAccessoryServerRef* server;
} state;

std::jthread worker;

const HAPService* const services[] = {
	&accessoryInformationService,
	&hapProtocolInformationService,
	&pairingService,
	&lightBulbService,
	nullptr,
};

const HAPAccessory accessory = {
	.aid = 1,
	.category = kHAPAccessoryCategory_Lighting,
	.name = "Threads Light Bulb",
	.manufacturer = "HomeKitADK",
	.model = "LightBulbThreads1,1",
	.serialNumber = "000000000002",
	.firmwareVersion = "1",
	.hardwareVersion = "1",
	.services = services,
	.callbacks = { .identify = IdentifyAccessory },
};

// Context passed by value through the run loop (at most 255 bytes).
struct ToggleContext {
	uint32_t sequence;
};

// Runs on the run loop thread.
void HandleToggle(void* _Nullable context, size_t contextSize) {
	HAPAssert(context && contextSize == sizeof(ToggleContext));
	ToggleContext toggle;
	HAPRawBufferCopyBytes(&toggle, context, sizeof toggle);
	if (!state.server || HAPAccessoryServerGetState(state.server) != kHAPAccessoryServerState_Running) {
		return;
	}
	state.lightBulbOn = !state.lightBulbOn;
	HAPLogInfo(&kHAPLog_Default, "Toggle %u: %s", toggle.sequence, state.lightBulbOn ? "on" : "off");
	HAPAccessoryServerRaiseEvent(state.server, &lightBulbOnCharacteristic, &lightBulbService, &accessory);
}

// Runs on the worker thread: only schedules callbacks.
void ToggleLoop(std::stop_token stopToken) {
	for (uint32_t sequence = 0; !stopToken.stop_requested(); sequence++) {
		std::this_thread::sleep_for(kToggleInterval);
		ToggleContext toggle = { .sequence = sequence };
		HAPError err = HAPPlatformRunLoopScheduleCallback(HandleToggle, &toggle, sizeof toggle);
		if (err) {
			// Self-pipe full: the toggle is dropped.
			HAPLogError(&kHAPLog_Default, "HAPPlatformRunLoopScheduleCallback failed: %u", err);
		}
	}
}

}

extern "C" {

HAPError IdentifyAccessory(HAPAccessoryServerRef*, const HAPAccessoryIdentifyRequest*, void* _Nullable) {
	HAPLogInfo(&kHAPLog_Default, "%s", __func__);
	return kHAPError_None;
}

HAPError HandleLightBulbOnRead(
		HAPAccessoryServerRef*,
		const HAPBoolCharacteristicReadRequest*,
		bool* value,
		void* _Nullable) {
	*value = state.lightBulbOn;
	HAPLogInfo(&kHAPLog_Default, "%s: %s", __func__, *value ? "true" : "false");
	return kHAPError_None;
}

HAPError HandleLightBulbOnWrite(
		HAPAccessoryServerRef* server,
		const HAPBoolCharacteristicWriteRequest* request,
		bool value,
		void* _Nullable) {
	HAPLogInfo(&kHAPLog_Default, "%s: %s", __func__, value ? "true" : "false");
	if (state.lightBulbOn != value) {
		state.lightBulbOn = value;
		HAPAccessoryServerRaiseEvent(server, request->characteristic, request->service, request->accessory);
	}
	return kHAPError_None;
}

void AppCreate(HAPAccessoryServerRef* server, HAPPlatformKeyValueStoreRef) {
	HAPPrecondition(server);
	state.server = server;
}

void AppRelease(void) {
}

void AppAccessoryServerStart(void) {
	HAPAccessoryServerStart(state.server, &accessory);
	// Also called again after a factory reset: start the worker once.
	if (!worker.joinable()) {
		worker = std::jthread(ToggleLoop);
	}
}

void AccessoryServerHandleUpdatedState(HAPAccessoryServerRef* server, void* _Nullable) {
	switch (HAPAccessoryServerGetState(server)) {
		case kHAPAccessoryServerState_Idle:
			HAPLogInfo(&kHAPLog_Default, "Accessory Server State did update: Idle.");
			return;
		case kHAPAccessoryServerState_Running:
			HAPLogInfo(&kHAPLog_Default, "Accessory Server State did update: Running.");
			return;
		case kHAPAccessoryServerState_Stopping:
			HAPLogInfo(&kHAPLog_Default, "Accessory Server State did update: Stopping.");
			return;
	}
	HAPFatalError();
}

const HAPAccessory* AppGetAccessoryInfo(void) {
	return &accessory;
}

// Declared in Applications/Main.c.
void AppInitialize(HAPAccessoryServerOptions*, HAPPlatform*, HAPAccessoryServerCallbacks*) {
}

void AppDeinitialize(void) {
	// Stops and joins the worker thread.
	worker = std::jthread();
}

}
