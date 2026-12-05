#!/bin/sh
# Generates the project, builds the test targets from xcodegen/tests.yml
# and the check tools from xcodegen/examples.yml (no network activity)
# and runs them. Exits with a non-zero code on the first failure.
#
# Usage: xcodegen/run_tests.sh [CONFIGURATION...]
#   CONFIGURATION  Debug and/or Release (default: both)

set -eu

cd "$(dirname "$0")/.."

TESTS="
HAPCryptoTest
HAPAccessorySetupGetSetupHashTest
HAPAccessorySetupGetSetupPayloadTest
HAPAccessorySetupTest
HAPBase+FloatTests
HAPBase+IntTests
HAPBase+StringTests
HAPImportTest
HAPIPAccessoryProtocolReadCharacteristicWriteRequestsTest
HAPIPAccessoryProtocolReadPrepareWriteRequestTest
HAPIPAccessoryProtocolReadStringCharacteristicWriteRequestsTest
HAPIPAccessoryProtocolSerializeCharacteristicReadResponseTest
HAPIPAccessoryProtocolSerializeStringCharacteristicReadResponseTest
HAPJSONUtilsTest
HAPTLVTest
HAPUTF8Test
HAPUUIDTest
util_base64_test
hap-cpp-check
hap-runloop-thread-check
"

configurations=${*:-Debug Release}

xcodegen generate --quiet

for configuration in $configurations; do
	for test in $TESTS; do
		echo "=== build $configuration $test"
		if ! xcodebuild -project HomeKitADK.xcodeproj \
			-configuration "$configuration" -target "$test" \
			-quiet build; then
			echo "BUILD FAILED: $configuration $test" >&2
			exit 1
		fi
	done
	for test in $TESTS; do
		# Leading newline: test output may not end with one.
		printf '\n=== run %s %s\n' "$configuration" "$test"
		if ! "build/$configuration/$test"; then
			echo "TEST FAILED: $configuration $test" >&2
			exit 1
		fi
	done
done

printf '\nALL TESTS PASSED\n'
