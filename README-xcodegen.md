# HomeKit ADK - XcodeGen / NinjaGen build

Fork of [apple/HomeKitADK](https://github.com/apple/HomeKitADK) that builds
the HAP library with XcodeGen (macOS) and NinjaGen (Linux) and can be used
as a git submodule in other projects.

Work in progress.

## Requirements

- Xcode, XcodeGen
- OpenSSL 4 (`brew install openssl@4`)

## Building

```sh
xcodegen generate
```

## Using as a submodule

TODO

## Provisioning

TODO

## Limitations

- HAP over IP only; no BLE, NFC or hardware MFi authentication.
- Not certified; for personal use only.

## Changes relative to upstream

See [CHANGES-xcodegen.md](CHANGES-xcodegen.md).
