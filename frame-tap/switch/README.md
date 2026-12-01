# Optional Switch module patch: explicit source metadata

Upstream: https://github.com/TomasUribe/switch-frame-tap
Base: v0.7.23, a024ac0eca1e22044744ed85fb7c2eb9ad5d34b4.
Upstream GPL-2.0 LICENSE and NOTICE apply. This is a development patch,
not a published Switch release. FPS profiles are not implemented by this patch.

Apply `0001-explicit-source-metadata.patch` with `git apply` in a clean checkout
of the base. It adds the optional SFTM command, which asks for the two source
flags documented in `../SOURCE-METADATA.md`. Without that request the module
keeps the stock wire flags. SFTQ / viewer loss resets the request.
The diagnostic module version is `0.7.23-dock-source1`.

Build with the upstream `tier4/applet-mitm/build.sh` and a compatible SDK.
Versions used for the native development build:

- Atmosphère 1.12.2, commit 4e3f37038d9e82dde7054897213ab32b2ecf651f;
- libnx b156b4774fb2df7b93402169509266da7547fc4c;
- devkitA64 GCC15.2.0;
- upstream `patch_libstrat.py` applied to the Atmosphère tree.

When building natively, install libnx into a local staging directory, including
its `external/bsd/include` headers. Set `DEVKITPRO`/`DEVKITA64` to the compiler
and `LIBNX` to that staging directory. Copy the module to
`Atmosphere/stratosphere/applet-mitm` as upstream build.sh does, then run
`make nx_release` there. Do not replace the console's Atmosphère or firmware.

Check the command extension on the host:

```
c++ -std=c++17 -I /path/to/patched-source/tier4/applet-mitm/source \
  frame-tap/switch/tests/source_message_test.cpp -o /tmp/sft-source-message-test
/tmp/sft-source-message-test
```

The dock must first be built with source-flag support. Back up the existing
Switch `0100000000000C20/exefs.nsp` before testing a new module. Preserve the
manager, donor and configuration. Runtime menu/game audio and compatibility
still require console validation; a successful build alone does not prove them.
