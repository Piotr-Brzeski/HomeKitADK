# Changes relative to apple/HomeKitADK

This fork is based on [apple/HomeKitADK](https://github.com/apple/HomeKitADK)
at commit `fb201f9` and contains the modifications listed below.
Per the Apache License 2.0, every modified upstream file carries a notice
in its header referring to this file.

## Added files

- `project.yml`, `hap.yml`, `xcodegen/` - build description for XcodeGen
  (macOS) and NinjaGen (Linux), helper scripts and examples.
- `CHANGES.md` - documentation of the fork.

## Modified upstream files

- `README.md` - rewritten as the documentation of the fork (XcodeGen
  build, use as a submodule); the upstream description is kept, the
  links to the upstream documentation are in the last section.
- `PAL/POSIX/HAPPlatformRandomNumber.c` - macOS support. On
  `__APPLE__` the Linux-only `getrandom` syscall (`linux/random.h`,
  `syscall.h`) is replaced with `arc4random_buf(3)`. The check for an
  all-zero result and the Linux code path are unchanged.
- `PAL/POSIX/HAPPlatform.c` - `SystemInfo()` declared as
  `SystemInfo(void)`, required by clang `-Wstrict-prototypes` (enabled by
  default in Xcode projects).
- `PAL/Crypto/OpenSSL/HAPOpenSSL.c` - port to the OpenSSL 3/4 API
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
- `PAL/Crypto/OpenSSL/HAPOpenSSL.c` - ChaCha20-Poly1305 with the
  64-bit nonces used by HAP (Pair Setup `"PS-Msg05"`, Pair Verify, session
  counters). OpenSSL 3 and later accept only 96-bit nonces for this cipher
  (`EVP_CTRL_AEAD_SET_IVLEN` fails for any other length; OpenSSL 1.1
  padded shorter nonces internally), so pairing with an iPhone failed with
  an assertion at Pair Setup M5. Nonces shorter than 96 bits are now
  padded with leading zeros, as OpenSSL 1.1 and the MbedTLS backend
  (`PAL/Crypto/MbedTLS/HAPMbedTLS.c`) do; longer nonces are rejected
  with `HAPPrecondition`. The original code fails the same way with
  OpenSSL 3/4, so the differential test of the port above (old and new
  code on the same OpenSSL) and HAPCryptoTest (96-bit nonces only) did not
  detect it.
- `PAL/POSIX/HAPPlatformTCPStreamManager.c` - a connection reset by
  the peer before `accept` no longer terminates the process. On macOS
  `setsockopt(TCP_NODELAY)` on such a socket fails with `EINVAL`, and
  `HAPPlatformTCPStreamManagerAcceptTCPStream` called `HAPFatalError`, so
  any host on the network could stop the accessory without pairing. The
  socket is now closed and `kHAPError_Busy` is returned (as for
  `ECONNABORTED` from `accept`); the caller in `HAP/` logs it and keeps
  running.
- `Tests/HAPCryptoTest.c` - RFC 8439 A.5 ChaCha20-Poly1305 vector
  (nonce with a zero 32-bit prefix) tested with the full 96-bit nonce and
  with the 64-bit nonce, one-shot and incremental.
- `Tests/HAPCryptoTest.c` - the macro `test_chacha20_poly1305_inc`
  did not compile (missing opening brace and local variables), so the
  tests under `#if HAP_IP` (HMAC-SHA1, AES-CTR, incremental
  ChaCha20-Poly1305) were never built upstream: the test does not include
  `HAP+Internal.h` and `HAP_IP` was undefined. The macro is now a
  self-contained block (loop index `size_t` for `-Wsign-compare`) and
  the test targets define `HAP_IP=1` (`xcodegen/tests.yml`).
- `HAP/HAP.h` - documentation comments of the seven characteristic
  `handleWrite` callbacks name the parameter `value` instead of `val`
  (clang `-Wdocumentation`, enabled by default in Xcode projects, reports
  the mismatch when the header is compiled as C++). Comments only.
