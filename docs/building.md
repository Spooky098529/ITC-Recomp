# Building from source

You need clang, lld, CMake (3.25 or newer), Ninja, Python 3 and the Vulkan
SDK, and on Linux the development packages SDL needs (X11, Wayland, ALSA,
PulseAudio, PipeWire). The third-party libraries (SDL, FFmpeg, xxHash, Monocypher, simde,
Vulkan-Headers, OpenXR-SDK) are submodules in `itc_recomp/thirdparty/`; stb_dxt is a file there.

```sh
git clone --recursive https://github.com/Spooky098529/ITC-Recomp.git
cd ITC-Recomp/itc_recomp
cmake --preset linux-amd64-release
cmake --build out/build/linux-amd64-release
```

This builds `itc_recomp/out/build/linux-amd64-release/itc` (and the settings
window, `itcconfig`, when Qt 6 is installed). Put them in the game folder
with `itc_recomp/itc.toml`.

The Windows version is cross-compiled on Linux (clang and Microsoft's
libraries fetched with xwin); see [docs/windows.md](windows.md).

How the source is laid out: [code-layout.md](code-layout.md).
