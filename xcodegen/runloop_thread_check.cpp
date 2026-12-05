// Run loop thread-safety check (target hap-runloop-thread-check).
//
// Several threads call HAPPlatformRunLoopScheduleCallback concurrently
// while the POSIX PAL run loop runs on the main thread. Checks that:
// - every scheduled callback is executed exactly once on the run loop
//   thread,
// - callbacks from one thread are executed in the order they were
//   scheduled,
// - the context is copied (passed by value),
// - data written by a thread before scheduling (plain, non-atomic) is
//   visible in the callback (run loop memory barriers / pipe).
// No network activity. Intended to be run also with Thread Sanitizer:
//   xcodebuild -project HomeKitADK.xcodeproj -configuration Debug \
//     -target hap-runloop-thread-check ENABLE_THREAD_SANITIZER=YES \
//     SYMROOT=build/TSan OBJROOT=build/TSan
//
// Note: when the self-pipe is full, HAPPlatformRunLoopScheduleCallback
// fails with kHAPError_Unknown and the callback is dropped; callers have
// to retry (done here).

#include "HAP.h"
#include "HAPPlatform+Init.h"
#include "HAPPlatformKeyValueStore+Init.h"
#include "HAPPlatformRunLoop+Init.h"

#include <array>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <system_error>
#include <thread>
#include <vector>

#include <unistd.h> // mkdtemp

namespace {

constexpr uint32_t kThreads = 4;
constexpr uint32_t kCallbacksPerThread = 2000;
constexpr uint32_t kTotalCallbacks = kThreads * kCallbacksPerThread;
constexpr HAPTime kTimeout = 60 * HAPSecond;

// Written by the scheduling thread before scheduling, read in the callback.
std::array<std::array<uint64_t, kCallbacksPerThread>, kThreads> payloads;

// Accessed only on the run loop thread.
std::array<uint32_t, kThreads> nextSequence {};
uint32_t numReceived = 0;
uint32_t numErrors = 0;
bool timedOut = false;
std::thread::id runLoopThread;

// Statistics from the scheduling threads.
std::atomic<uint32_t> numRetries { 0 };

// Set on timeout: the run loop no longer reads the self-pipe, so the
// scheduling threads must not retry forever.
std::atomic<bool> abortScheduling { false };

struct CallbackContext {
	uint32_t thread;
	uint32_t sequence;
	const uint64_t* payload;
};

uint64_t ExpectedPayload(uint32_t thread, uint32_t sequence) {
	return (uint64_t(thread) << 32 | sequence) ^ 0x5A5A5A5A5A5A5A5AULL;
}

void HandleCallback(void* _Nullable context, size_t contextSize) {
	if (std::this_thread::get_id() != runLoopThread) {
		numErrors++;
	}
	if (!context || contextSize != sizeof(CallbackContext)) {
		numErrors++;
		return;
	}
	CallbackContext callbackContext;
	HAPRawBufferCopyBytes(&callbackContext, context, sizeof callbackContext);
	if (callbackContext.thread >= kThreads) {
		numErrors++;
		return;
	}
	if (callbackContext.sequence != nextSequence[callbackContext.thread]) {
		numErrors++;
	}
	nextSequence[callbackContext.thread] = callbackContext.sequence + 1;
	if (*callbackContext.payload != ExpectedPayload(callbackContext.thread, callbackContext.sequence)) {
		numErrors++;
	}
	numReceived++;
	if (numReceived == kTotalCallbacks) {
		HAPPlatformRunLoopStop();
	}
}

void HandleTimeout(HAPPlatformTimerRef, void* _Nullable) {
	timedOut = true;
	abortScheduling = true;
	HAPPlatformRunLoopStop();
}

void ScheduleCallbacks(uint32_t thread) {
	for (uint32_t sequence = 0; sequence < kCallbacksPerThread; sequence++) {
		payloads[thread][sequence] = ExpectedPayload(thread, sequence);
		CallbackContext context = { .thread = thread, .sequence = sequence, .payload = &payloads[thread][sequence] };
		while (HAPPlatformRunLoopScheduleCallback(HandleCallback, &context, sizeof context) != kHAPError_None) {
			// Self-pipe full: retry later.
			if (abortScheduling) {
				return;
			}
			numRetries++;
			std::this_thread::sleep_for(std::chrono::milliseconds(1));
		}
		// Context was copied: overwriting it must not affect the callback.
		context = {};
	}
}

}

int main() {
	std::string storeDirectory = (std::filesystem::temp_directory_path() / "hap-runloop-check-XXXXXX").string();
	if (!mkdtemp(storeDirectory.data())) {
		std::perror("mkdtemp");
		return EXIT_FAILURE;
	}

	static HAPPlatformKeyValueStore keyValueStore;
	const HAPPlatformKeyValueStoreOptions keyValueStoreOptions = { .rootDirectory = storeDirectory.c_str() };
	HAPPlatformKeyValueStoreCreate(&keyValueStore, &keyValueStoreOptions);
	const HAPPlatformRunLoopOptions runLoopOptions = { .keyValueStore = &keyValueStore };
	HAPPlatformRunLoopCreate(&runLoopOptions);

	runLoopThread = std::this_thread::get_id();

	HAPPlatformTimerRef timer;
	HAPError err = HAPPlatformTimerRegister(&timer, HAPPlatformClockGetCurrent() + kTimeout, HandleTimeout, nullptr);
	HAPAssert(!err);

	auto start = std::chrono::steady_clock::now();
	std::vector<std::thread> threads;
	for (uint32_t thread = 0; thread < kThreads; thread++) {
		threads.emplace_back(ScheduleCallbacks, thread);
	}

	HAPPlatformRunLoopRun();

	for (auto& thread : threads) {
		thread.join();
	}
	auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start);
	if (!timedOut) {
		HAPPlatformTimerDeregister(timer);
	}
	HAPPlatformRunLoopRelease();

	std::error_code error;
	std::filesystem::remove_all(storeDirectory, error);

	bool ok = !timedOut && numErrors == 0 && numReceived == kTotalCallbacks;
	std::printf(
			"hap-runloop-thread-check: %s - threads %u, callbacks %u/%u, errors %u, retries %u, %lld ms%s\n",
			ok ? "OK" : "FAILED",
			kThreads,
			numReceived,
			kTotalCallbacks,
			numErrors,
			numRetries.load(),
			static_cast<long long>(elapsed.count()),
			timedOut ? ", TIMEOUT" : "");
	return ok ? EXIT_SUCCESS : EXIT_FAILURE;
}
