#!/bin/sh
# Prints XcodeGen/NinjaGen "sources" entries for the given files and
# directories (all *.c and *.h files of a directory, sorted).
# Headers get "buildPhase: none"; every file is placed in a group named
# after its directory.
# Run once from the repository root; the output is pasted into the yml
# files and committed (the ADK sources do not change).
#
# Usage: xcodegen/list_sources.sh [-p PREFIX] [-x FILE]... PATH...
#   -p PREFIX prepend PREFIX to every printed path (not to the group),
#             e.g. "../" for yml files in xcodegen/
#   -x FILE   skip FILE (path relative to the repository root)
#   PATH      directory or single file, relative to the repository root
#
# Example (hap-pal-posix):
#   xcodegen/list_sources.sh -x PAL/POSIX/HAPPlatformMFiHWAuth.c \
#     PAL/POSIX PAL/Mock/HAPPlatformMFiHWAuth.c \
#     PAL/Mock/HAPPlatformMFiHWAuth+Init.h

set -eu

prefix=""
if [ $# -ge 2 ] && [ "$1" = "-p" ]; then
	prefix=$2
	shift 2
fi

excluded=""
while [ $# -ge 2 ] && [ "$1" = "-x" ]; do
	excluded="$excluded
$2"
	shift 2
done

if [ $# -eq 0 ]; then
	echo "usage: $0 [-p PREFIX] [-x FILE]... PATH..." >&2
	exit 1
fi

print_entry() {
	file=$1
	if printf '%s\n' "$excluded" | grep -qxF "$file"; then
		return
	fi
	echo "      - path: $prefix$file"
	echo "        group: $(dirname "$file")"
	case $file in
		*.h) echo "        buildPhase: none" ;;
	esac
}

for path in "$@"; do
	path=${path%/}
	if [ -d "$path" ]; then
		find "$path" -maxdepth 1 -type f \( -name '*.c' -o -name '*.h' \) |
			LC_ALL=C sort |
			while read -r file; do
				print_entry "$file"
			done
	elif [ -f "$path" ]; then
		print_entry "$path"
	else
		echo "$0: $path: not found" >&2
		exit 1
	fi
done
