#!/bin/sh
# Provisions a local key-value store for a HAP accessory (macOS / Linux).
# Based on Tools/provision_raspi.sh (local store only, HAP over IP, no
# display / NFC / Software Token).
#
# Runs AccessorySetupGenerator and writes to the store directory the files
# read by PAL/POSIX/HAPPlatformAccessorySetup.c (domain 0x40):
#   40.10  setup info: SRP salt (16 B) + verifier (384 B), binary
#   40.11  setup ID: "XXXX\0"
#   40.12  setup code: "XXX-XX-XXX\0"
# Other files in the store (pairings, accessory state) are kept.
# Prints the setup code, the setup payload (X-HM://...) and, if qrencode
# is installed, the QR code.
#
# Usage: xcodegen/provision.sh --category N [--setup-code XXX-XX-XXX]
#          [--setup-id XXXX] [--generator PATH] [STORE]
#   --category N    accessory category (e.g. 5 = Lighting, see
#                   Tools/provision_raspi.sh --help)
#   --setup-code    fixed setup code (default: random)
#   --setup-id      fixed setup ID (default: random)
#   --generator     AccessorySetupGenerator binary (default: build/Release
#                   or build/Debug of this repository)
#   STORE           key-value store directory (default: .HomeKitStore in
#                   the current directory, as used by the Lightbulb example)

set -eu

fail() {
	echo "provision.sh: $1" >&2
	exit 1
}

repository=$(cd "$(dirname "$0")/.." && pwd)

category=""
setupCode=""
setupID=""
generator=""
store=""
while [ $# -gt 0 ]; do
	case $1 in
		--category)
			[ $# -ge 2 ] || fail "--category requires a value"
			category=$2
			shift 2
			;;
		--setup-code)
			[ $# -ge 2 ] || fail "--setup-code requires a value"
			setupCode=$2
			shift 2
			;;
		--setup-id)
			[ $# -ge 2 ] || fail "--setup-id requires a value"
			setupID=$2
			shift 2
			;;
		--generator)
			[ $# -ge 2 ] || fail "--generator requires a value"
			generator=$2
			shift 2
			;;
		-h | --help)
			sed -n '2,/^$/s/^# \{0,1\}//p' "$0"
			exit 0
			;;
		-*)
			fail "unknown option $1"
			;;
		*)
			[ -z "$store" ] || fail "too many arguments"
			store=$1
			shift
			;;
	esac
done
[ -n "$category" ] || fail "--category not specified"
store=${store:-.HomeKitStore}

if [ -z "$generator" ]; then
	for configuration in Release Debug; do
		if [ -x "$repository/build/$configuration/AccessorySetupGenerator" ]; then
			generator="$repository/build/$configuration/AccessorySetupGenerator"
			break
		fi
	done
	[ -n "$generator" ] || fail "AccessorySetupGenerator not found; build it first:
  xcodebuild -project HomeKitADK.xcodeproj -configuration Release -target AccessorySetupGenerator"
fi
[ -x "$generator" ] || fail "$generator is not executable"

command -v perl >/dev/null || fail "perl is required"

set -- --ip --category "$category"
[ -z "$setupCode" ] || set -- "$@" --setup-code "$setupCode"
[ -z "$setupID" ] || set -- "$@" --setup-id "$setupID"

# Output lines: version, setup code, salt, verifier, setup ID, payload.
# (AccessorySetupGenerator error messages do not end with a newline.)
output=$("$generator" "$@") || { echo >&2; fail "AccessorySetupGenerator failed"; }
version=$(printf '%s\n' "$output" | sed -n 1p)
setupCode=$(printf '%s\n' "$output" | sed -n 2p)
salt=$(printf '%s\n' "$output" | sed -n 3p)
verifier=$(printf '%s\n' "$output" | sed -n 4p)
setupID=$(printf '%s\n' "$output" | sed -n 5p)
payload=$(printf '%s\n' "$output" | sed -n 6p)
[ "$version" = "1" ] || fail "incompatible AccessorySetupGenerator output (version $version)"

mkdir -p "$store"
setupInfoFile="$store/40.10"
setupIDFile="$store/40.11"
setupCodeFile="$store/40.12"

perl -e 'print pack("H*", $ARGV[0])' "$salt$verifier" > "$setupInfoFile"
printf '%s\000' "$setupID" > "$setupIDFile"
printf '%s\000' "$setupCode" > "$setupCodeFile"

check_size() {
	size=$(wc -c < "$1" | tr -d ' ')
	[ "$size" -eq "$2" ] || fail "$1: size $size, expected $2"
}
check_size "$setupInfoFile" 400
check_size "$setupIDFile" 5
check_size "$setupCodeFile" 11

echo "================================================================================"
echo "Key-value store: $store"
echo "Setup code:      $setupCode"
echo "Setup payload:   $payload"
echo "================================================================================"
if command -v qrencode >/dev/null; then
	qrencode -t ANSIUTF8 "$payload"
else
	echo "qrencode not installed (brew install qrencode) - no QR code."
fi
