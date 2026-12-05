// C++ compatibility check for HomeKit ADK headers (target hap-cpp-check).
//
// Includes HAP.h and all PAL POSIX "+Init.h" headers and is compiled as
// C++23 with -Wall -Wextra -pedantic -Werror, like consumer projects.
// Defines an accessory with C++ designated initializers and lambda
// callbacks, creates the platform objects and the accessory server and
// releases them without starting the server (no network activity).
// The key-value store is placed in a temporary directory.

#include "HAP.h"
#include "HAPPlatform+Init.h"
#include "HAPPlatformAccessorySetup+Init.h"
#include "HAPPlatformAccessorySetupDisplay+Init.h"
#include "HAPPlatformAccessorySetupNFC+Init.h"
#include "HAPPlatformBLEPeripheralManager+Init.h"
#include "HAPPlatformKeyValueStore+Init.h"
#include "HAPPlatformLog+Init.h"
#include "HAPPlatformMFiHWAuth+Init.h"
#include "HAPPlatformMFiTokenAuth+Init.h"
#include "HAPPlatformRunLoop+Init.h"
#include "HAPPlatformServiceDiscovery+Init.h"
#include "HAPPlatformTCPStreamManager+Init.h"

#include <array>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <system_error>

#include <unistd.h> // mkdtemp

namespace {

bool lightBulbOn = false;

const HAPBoolCharacteristic lightBulbOnCharacteristic = {
	.format = kHAPCharacteristicFormat_Bool,
	.iid = 0x0033,
	.characteristicType = &kHAPCharacteristicType_On,
	.debugDescription = kHAPCharacteristicDebugDescription_On,
	.manufacturerDescription = nullptr,
	.properties = {
		.readable = true,
		.writable = true,
		.supportsEventNotification = true,
		.hidden = false,
		.requiresTimedWrite = false,
		.supportsAuthorizationData = false,
		.ip = { .controlPoint = false, .supportsWriteResponse = false },
		.ble = {
			.supportsBroadcastNotification = true,
			.supportsDisconnectedNotification = true,
			.readableWithoutSecurity = false,
			.writableWithoutSecurity = false,
		},
	},
	.callbacks = {
		.handleRead = [](HAPAccessoryServerRef*, const HAPBoolCharacteristicReadRequest*, bool* value, void*) {
			*value = lightBulbOn;
			return kHAPError_None;
		},
		.handleWrite = [](HAPAccessoryServerRef* server, const HAPBoolCharacteristicWriteRequest* request, bool value, void*) {
			if (lightBulbOn != value) {
				lightBulbOn = value;
				HAPAccessoryServerRaiseEvent(server, request->characteristic, request->service, request->accessory);
			}
			return kHAPError_None;
		},
	},
};

const HAPCharacteristic* const lightBulbCharacteristics[] = { &lightBulbOnCharacteristic, nullptr };

const HAPService lightBulbService = {
	.iid = 0x0030,
	.serviceType = &kHAPServiceType_LightBulb,
	.debugDescription = kHAPServiceDebugDescription_LightBulb,
	.name = "Light Bulb",
	.properties = { .primaryService = true, .hidden = false, .ble = { .supportsConfiguration = false } },
	.linkedServices = nullptr,
	.characteristics = lightBulbCharacteristics,
};

const HAPService* const services[] = { &lightBulbService, nullptr };

[[maybe_unused]] const HAPAccessory accessory = {
	.aid = 1,
	.category = kHAPAccessoryCategory_Lighting,
	.name = "hap-cpp-check",
	.manufacturer = "HomeKitADK",
	.model = "CppCheck1,1",
	.serialNumber = "000000000001",
	.firmwareVersion = "1",
	.hardwareVersion = "1",
	.services = services,
	.callbacks = {
		.identify = [](HAPAccessoryServerRef*, const HAPAccessoryIdentifyRequest*, void*) {
			return kHAPError_None;
		},
	},
};

// Number of services and characteristics of the accessory.
constexpr size_t kAttributeCount = 2;

}

int main() {
	HAPAssert(HAPGetCompatibilityVersion() == HAP_COMPATIBILITY_VERSION);

	std::string storeDirectory = (std::filesystem::temp_directory_path() / "hap-cpp-check-XXXXXX").string();
	if (!mkdtemp(storeDirectory.data())) {
		std::perror("mkdtemp");
		return EXIT_FAILURE;
	}

	HAPPlatform platform {};

	static HAPPlatformKeyValueStore keyValueStore;
	const HAPPlatformKeyValueStoreOptions keyValueStoreOptions = { .rootDirectory = storeDirectory.c_str() };
	HAPPlatformKeyValueStoreCreate(&keyValueStore, &keyValueStoreOptions);
	platform.keyValueStore = &keyValueStore;

	static HAPPlatformAccessorySetup accessorySetup;
	const HAPPlatformAccessorySetupOptions accessorySetupOptions = { .keyValueStore = &keyValueStore };
	HAPPlatformAccessorySetupCreate(&accessorySetup, &accessorySetupOptions);
	platform.accessorySetup = &accessorySetup;

	static HAPPlatformTCPStreamManager tcpStreamManager;
	const HAPPlatformTCPStreamManagerOptions tcpStreamManagerOptions = {
		.interfaceName = nullptr,
		.port = kHAPNetworkPort_Any,
		.maxConcurrentTCPStreams = kHAPIPSessionStorage_DefaultNumElements,
	};
	HAPPlatformTCPStreamManagerCreate(&tcpStreamManager, &tcpStreamManagerOptions);
	platform.ip.tcpStreamManager = &tcpStreamManager;

	static HAPPlatformServiceDiscovery serviceDiscovery;
	const HAPPlatformServiceDiscoveryOptions serviceDiscoveryOptions = { .interfaceName = nullptr };
	HAPPlatformServiceDiscoveryCreate(&serviceDiscovery, &serviceDiscoveryOptions);
	platform.ip.serviceDiscovery = &serviceDiscovery;

	static HAPPlatformMFiTokenAuth mfiTokenAuth;
	const HAPPlatformMFiTokenAuthOptions mfiTokenAuthOptions = { .keyValueStore = &keyValueStore };
	HAPPlatformMFiTokenAuthCreate(&mfiTokenAuth, &mfiTokenAuthOptions);
	platform.authentication.mfiTokenAuth = HAPPlatformMFiTokenAuthIsProvisioned(&mfiTokenAuth) ? &mfiTokenAuth : nullptr;

	const HAPPlatformRunLoopOptions runLoopOptions = { .keyValueStore = &keyValueStore };
	HAPPlatformRunLoopCreate(&runLoopOptions);

	// IP accessory server storage (as in Applications/Main.c).
	static std::array<HAPIPSession, kHAPIPSessionStorage_DefaultNumElements> ipSessions;
	static uint8_t ipInboundBuffers[ipSessions.size()][kHAPIPSession_DefaultInboundBufferSize];
	static uint8_t ipOutboundBuffers[ipSessions.size()][kHAPIPSession_DefaultOutboundBufferSize];
	static HAPIPEventNotificationRef ipEventNotifications[ipSessions.size()][kAttributeCount];
	for (size_t i = 0; i < ipSessions.size(); i++) {
		ipSessions[i].inboundBuffer.bytes = ipInboundBuffers[i];
		ipSessions[i].inboundBuffer.numBytes = sizeof ipInboundBuffers[i];
		ipSessions[i].outboundBuffer.bytes = ipOutboundBuffers[i];
		ipSessions[i].outboundBuffer.numBytes = sizeof ipOutboundBuffers[i];
		ipSessions[i].eventNotifications = ipEventNotifications[i];
		ipSessions[i].numEventNotifications = kAttributeCount;
	}
	static std::array<HAPIPReadContextRef, kAttributeCount> ipReadContexts;
	static std::array<HAPIPWriteContextRef, kAttributeCount> ipWriteContexts;
	static uint8_t ipScratchBuffer[kHAPIPSession_DefaultScratchBufferSize];
	static HAPIPAccessoryServerStorage ipAccessoryServerStorage = {
		.sessions = ipSessions.data(),
		.numSessions = ipSessions.size(),
		.readContexts = ipReadContexts.data(),
		.numReadContexts = ipReadContexts.size(),
		.writeContexts = ipWriteContexts.data(),
		.numWriteContexts = ipWriteContexts.size(),
		.scratchBuffer = { .bytes = ipScratchBuffer, .numBytes = sizeof ipScratchBuffer },
	};

	HAPAccessoryServerOptions serverOptions {};
	serverOptions.maxPairings = kHAPPairingStorage_MinElements;
	serverOptions.ip.transport = &kHAPAccessoryServerTransport_IP;
	serverOptions.ip.accessoryServerStorage = &ipAccessoryServerStorage;

	HAPAccessoryServerCallbacks serverCallbacks {};
	serverCallbacks.handleUpdatedState = [](HAPAccessoryServerRef*, void*) {};

	static HAPAccessoryServerRef accessoryServer;
	HAPAccessoryServerCreate(&accessoryServer, &serverOptions, &platform, &serverCallbacks, nullptr);
	HAPAssert(HAPAccessoryServerGetState(&accessoryServer) == kHAPAccessoryServerState_Idle);

	HAPAccessoryServerRelease(&accessoryServer);
	HAPPlatformTCPStreamManagerRelease(&tcpStreamManager);
	HAPPlatformRunLoopRelease();

	std::error_code error;
	std::filesystem::remove_all(storeDirectory, error);

	std::puts("hap-cpp-check: OK");
	return EXIT_SUCCESS;
}
