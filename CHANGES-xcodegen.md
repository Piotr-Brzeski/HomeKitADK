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
- `PAL/Crypto/OpenSSL/HAPOpenSSL.c` (P3) - port to the OpenSSL 3/4 API
  without deprecated functions (builds with `OPENSSL_NO_DEPRECATED`):
  - HMAC-SHA1: `HMAC_CTX` / `HMAC_*` replaced with `EVP_MAC` ("HMAC",
    digest "SHA1").
  - SRP: `SRP_get_default_gN("3072")` replaced with the same group built
    from `BN_get_rfc3526_prime_3072` and g = 5 (RFC 5054, Appendix A),
    initialized once with `pthread_once`; `SRP_Calc_server_key` replaced
    with S = (A * v^u)^b mod N computed with `BN_mod_exp` / `BN_mod_mul`
    (private exponent b with `BN_FLG_CONSTTIME`).
  - `EVP_MD_CTX_create` / `EVP_MD_CTX_destroy` replaced with
    `EVP_MD_CTX_new` / `EVP_MD_CTX_free`.
  - `size_t` lengths passed to OpenSSL `int` parameters are checked with
    `HAPPrecondition(n <= INT_MAX)` before the conversion (clang
    `-Wshorten-64-to-32`, enabled by default in Xcode projects).
  Results are bit-for-bit identical to the original code (HAPCryptoTest
  and a one-off differential test of all `HAPCrypto.h` functions against
  the original implementation).
- `Tests/HAPCryptoTest.c` (P7) - the macro `test_chacha20_poly1305_inc`
  did not compile (missing opening brace and local variables), so the
  tests under `#if HAP_IP` (HMAC-SHA1, AES-CTR, incremental
  ChaCha20-Poly1305) were never built upstream: the test does not include
  `HAP+Internal.h` and `HAP_IP` was undefined. The macro is now a
  self-contained block (loop index `size_t` for `-Wsign-compare`) and
  the test targets define `HAP_IP=1` (`xcodegen/tests.yml`).
- `HAP/HAP.h` (P6) - documentation comments of the seven characteristic
  `handleWrite` callbacks name the parameter `value` instead of `val`
  (clang `-Wdocumentation`, enabled by default in Xcode projects, reports
  the mismatch when the header is compiled as C++). Comments only.
