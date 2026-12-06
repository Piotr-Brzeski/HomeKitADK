# HomeKit Accessory Development Kit (ADK) - XcodeGen build

Fork of [apple/HomeKitADK](https://github.com/apple/HomeKitADK) that builds
the HomeKit Accessory Protocol (HAP) library with
[XcodeGen](https://github.com/yonaskolb/XcodeGen) on macOS and can be used
as a git submodule in other projects (C or C++). Changes relative to
upstream are listed in [CHANGES.md](CHANGES.md).

Linux (NinjaGen) support is planned but not available yet.

## About the HomeKit ADK

The HomeKit ADK is used by silicon vendors and accessory manufacturers to build HomeKit compatible devices.

The HomeKit ADK implements key components of the HomeKit Accessory Protocol (HAP), which embodies the core principles Apple brings to smart home technology: security, privacy, and reliability.

The HomeKit Open Source ADK is an open-source version of the HomeKit Accessory Development Kit. It can be used by any developer to prototype non-commercial smart home accessories. For commercial accessories, accessory developers must continue to use the commercial version of the HomeKit ADK available through the MFi Program.

Go to the [Apple Developer Site](https://developer.apple.com/homekit/) if you like to learn more about developing HomeKit-enabled accessories and apps.

## Requirements

- macOS 27 with Xcode (Apple clang). Targets are built with
  `MACOSX_DEPLOYMENT_TARGET` 27.0.
- XcodeGen (`brew install xcodegen`).
- OpenSSL 4 from Homebrew (`brew install openssl@4`), expected in
  `/opt/homebrew/opt/openssl@4`. Programs link `libcrypto.4.dylib` from
  that location dynamically.
- A clang compiler (also on Linux): the ADK headers use clang nullability
  attributes (`_Nonnull`, `_Nullable`) and `__attribute__((diagnose_if))`.

## Targets

Library (`hap.yml`, the only file consumers include), static libraries:

| Target               | Contents                                              |
|----------------------|-------------------------------------------------------|
| `hap-core`           | `HAP/`, common `PAL/*.c`, `External/` (Base64, HTTP, JSON) |
| `hap-pal-posix`      | POSIX platform layer `PAL/POSIX/` + MFi HW auth stub from `PAL/Mock/` |
| `hap-crypto-openssl` | `PAL/Crypto/OpenSSL/HAPOpenSSL.c` (OpenSSL 3/4 API)   |

An application links all three and `libcrypto`.

Build configurations of the library:

| Configuration | Definitions                                    |
|---------------|------------------------------------------------|
| Debug         | `HAP_LOG_LEVEL=3`                              |
| Release       | `HAP_LOG_LEVEL=1`, `HAP_DISABLE_ASSERTS=1`     |

Preconditions (`HAPPrecondition`, checks of API arguments and state) stay
enabled in Release: a misuse of the API aborts with a log message.
`HAP_LOG_LEVEL` 1 logs errors and faults (and the message before every
abort); 3 logs everything.

Examples and tools (`xcodegen/examples.yml`, standalone project only):

- `AccessorySetupGenerator` - generates setup code, setup ID, SRP salt and
  verifier (used by `provision.sh`).
- `Lightbulb` - upstream example accessory (HAP over IP).
- `LightbulbThreads` - Lightbulb in C++23 with a worker thread that
  toggles the light every second through the run loop (see
  [Threads](#threads)).
- `hap-cpp-check` - compiles the ADK headers as C++23 with `-pedantic
  -Werror`, creates and releases an accessory server (no network).
- `hap-runloop-thread-check` - checks `HAPPlatformRunLoopScheduleCallback`
  from several threads (no network).

Tests (`xcodegen/tests.yml`): 18 upstream unit tests built against the core
with the mock platform layer (`hap-core-mock`, `hap-pal-mock`). BLE tests,
`HAPPlatformSystemCommandTest` and `HAPExhaustiveUTF8Test` are not built.

## Building the standalone project

```sh
xcodegen generate
xcodebuild -project HomeKitADK.xcodeproj -configuration Debug -alltargets
```

Products are placed in `build/Debug` or `build/Release`.

Run all tests and checks (Debug and Release, or the configurations given):

```sh
xcodegen/run_tests.sh
xcodegen/run_tests.sh Release
```

The script generates the project, builds and runs every test and exits with
a non-zero code on the first failure.

## Running the example

```sh
xcodegen generate
xcodebuild -project HomeKitADK.xcodeproj -configuration Release \
  -target AccessorySetupGenerator -target Lightbulb
mkdir -p ~/lightbulb && cd ~/lightbulb
/path/to/HomeKitADK/xcodegen/provision.sh --category 5
/path/to/HomeKitADK/build/Release/Lightbulb
```

`Lightbulb` keeps its key-value store in `.HomeKitStore` in the current
directory. `provision.sh` prints the setup code and the setup payload
(`X-HM://...`); add the accessory in the Home app with the code (or with the
QR code, printed when `qrencode` is installed). When the macOS firewall is
enabled, the system asks to allow incoming connections on the first start.

To remove the accessory, remove it in the Home app while the process is
running: the pairings are deleted from the store. Deleting the store
directory (after removing the accessory from Home) resets the accessory
completely: new identity, provisioning needed again.

## Provisioning and the key-value store

Before the first start an accessory needs a setup code. Write it to the
key-value store with `xcodegen/provision.sh`:

```
xcodegen/provision.sh --category N [--setup-code XXX-XX-XXX]
  [--setup-id XXXX] [--generator PATH] [STORE]
```

- `--category` - accessory category, e.g. 5 = Lighting, 8 = Switch
  (see `HAPAccessoryCategory` in `HAP/HAP.h`).
- `--setup-code`, `--setup-id` - fixed values (default: random).
- `--generator` - `AccessorySetupGenerator` binary (default: `build/Release`
  or `build/Debug` of this repository).
- `STORE` - store directory (default: `.HomeKitStore` in the current
  directory).

The POSIX key-value store is a directory with one file per entry, named
`DD.KK` (domain and key, two uppercase hex digits each):

| Domain  | Owner        | Files                                         |
|---------|--------------|-----------------------------------------------|
| `00-3F` | application  | free for the accessory's own state (Lightbulb uses `00.00`) |
| `40`    | PAL (provisioning) | `40.10` SRP salt (16 B) + verifier (384 B), binary; `40.11` setup ID `"XXXX\0"`; `40.12` setup code `"XXX-XX-XXX\0"` |
| `80-FF` | HAP core     | `90.*` accessory identity and configuration, `A0.*` pairings |

`provision.sh` replaces only the `40.*` files; pairings and state are kept.
The setup code itself (`40.12`) is not needed by HAP over IP (only the salt
and verifier are), but it is kept so that it can be read later.
The store contains the accessory's long-term secret key and the pairings:
keep the directory private.

## Using as a submodule

Add the fork to the consumer repository:

```sh
git submodule add https://github.com/Piotr-Brzeski/HomeKitADK.git HomeKitADK
```

`.gitmodules`:

```ini
[submodule "HomeKitADK"]
	path = HomeKitADK
	url = https://github.com/Piotr-Brzeski/HomeKitADK.git
```

Consumer `project.yml`:

```yaml
name: MyAccessory

settings:
  base:
    # Root of the submodule; used by all paths in hap.yml.
    HAP_ROOT: ${SRCROOT}/HomeKitADK
    MACOSX_DEPLOYMENT_TARGET: 27.0

include:
  - HomeKitADK/hap.yml

targets:
  MyAccessory:
    platform: macOS
    type: tool
    settings:
      base:
        CLANG_CXX_LANGUAGE_STANDARD: c++23
        # Required: with header maps Xcode finds "HAP.h" through a map
        # (-iquote) instead of SYSTEM_HEADER_SEARCH_PATHS, and the ADK
        # headers are no longer treated as system headers.
        USE_HEADERMAP: false
        # -isystem: no warnings from the ADK headers (clang extensions
        # such as _Nonnull are reported under -pedantic).
        SYSTEM_HEADER_SEARCH_PATHS:
          - ${HAP_ROOT}/HAP
          - ${HAP_ROOT}/PAL
          - ${HAP_ROOT}/PAL/POSIX
        # Only if the consumer uses OpenSSL headers itself:
        # HEADER_SEARCH_PATHS: /opt/homebrew/opt/openssl@4/include
        LIBRARY_SEARCH_PATHS: /opt/homebrew/opt/openssl@4/lib
        OTHER_LDFLAGS: -lcrypto
    sources:
      - Sources
    dependencies:
      - target: hap-core
      - target: hap-pal-posix
      - target: hap-crypto-openssl
```

Notes:

- `HAP_ROOT` must be set in the consumer project; `hap.yml` refers to all
  headers through it. Source paths in `hap.yml` are relative to the file and
  need no setting.
- With `USE_HEADERMAP: false` the consumer's own headers are found only next
  to the including file or through `HEADER_SEARCH_PATHS`.
- Include the headers as in `xcodegen/cpp_check.cpp`: `HAP.h` and the
  `HAPPlatform*+Init.h` headers of the POSIX platform layer. The headers
  have `extern "C"` guards and compile as C++23 with `-pedantic -Werror`.
- The libraries are built with their own `HAP_LOG_LEVEL`. Consumer code that
  uses the `HAPLog*` macros sets `HAP_LOG_LEVEL` itself (default 0 - no
  messages at all).
- Build the consumer with clang (`HAPPlatform*` structures and headers use
  clang extensions).

`xcodegen/cpp_check.cpp` (create the platform objects and the accessory
server) and `Applications/Main.c` (complete application with the run loop,
signals and factory reset) show the required setup.

## Threads

The ADK is single-threaded: call HAP and PAL functions only on the run loop
thread (the thread that calls `HAPPlatformRunLoopRun`). From other threads:

- Use `HAPPlatformRunLoopScheduleCallback`: the callback runs on the run loop
  thread. Its context is copied (at most 255 bytes), so pass data by value.
- The call does not block. When the internal pipe is full it returns
  `kHAPError_Unknown` and the callback is NOT scheduled: the caller must
  retry.
- `HAPPlatformRunLoopStop` is not thread-safe: call it from a callback on
  the run loop thread.

`xcodegen/lightbulb_threads.cpp` (target `LightbulbThreads`) is an example;
it was tested with Thread Sanitizer.

## Side effects and restrictions

- The POSIX platform layer calls `signal(SIGPIPE, SIG_IGN)`, which affects
  the whole process.
- Do not define `HAVE_MFI_HW_AUTH`: `hap-pal-posix` contains a stub of the
  MFi authentication coprocessor that reports it as present.

## Limitations

- HAP over IP only: no Bluetooth LE, NFC or hardware MFi authentication.
  The core contains BLE code; the POSIX
  platform layer provides only a stub of the BLE peripheral manager.
- The accessory is not certified (Home shows it as uncertified); for
  personal use only.
- macOS only for now (Linux planned).

## Changes relative to upstream

See [CHANGES.md](CHANGES.md). Among others: macOS support
in the POSIX platform layer, port of the OpenSSL backend to OpenSSL 3/4
(including ChaCha20-Poly1305 with 64-bit HAP nonces), and a fix for a
connection reset before `accept` that terminated the process.

## Upstream documentation

The upstream ADK documentation (Makefile build, platform ports, API) is
kept unchanged in the [Documentation](./Documentation/) directory as
markdown files. See the
[Getting Started Guide](./Documentation/getting_started.md#prerequisites)
for the upstream build.

A more user friendly `HTML` documentation can be generated from the
markdown files with the upstream Makefile:

```sh
make docs
```

The command above will prompt to open the generated HTML webpage. After the
command has finished, the webpage `./Documentation/api_docs/html/index.html`
can also be opened in a browser.
