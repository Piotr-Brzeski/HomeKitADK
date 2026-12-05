# Changes relative to apple/HomeKitADK

This fork is based on [apple/HomeKitADK](https://github.com/apple/HomeKitADK)
at commit `fb201f9` (branch `master`, unchanged upstream).
The branch `xcodegen` contains the modifications listed below.
Per the Apache License 2.0, every modified upstream file carries a notice
in its header referring to this file.

## Added files

- `project.yml`, `hap.yml`, `xcodegen/` - build description for XcodeGen
  (macOS) and NinjaGen (Linux), helper scripts and examples.
- `CHANGES-xcodegen.md`, `README-xcodegen.md` - documentation of the fork.

## Modified upstream files

- `PAL/POSIX/HAPPlatformRandomNumber.c` (P1) - macOS support. On
  `__APPLE__` the Linux-only `getrandom` syscall (`linux/random.h`,
  `syscall.h`) is replaced with `arc4random_buf(3)`. The check for an
  all-zero result and the Linux code path are unchanged.
- `PAL/POSIX/HAPPlatform.c` (P5) - `SystemInfo()` declared as
  `SystemInfo(void)`, required by clang `-Wstrict-prototypes` (enabled by
  default in Xcode projects).
