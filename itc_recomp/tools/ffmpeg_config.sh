#!/bin/bash
# Generates the files FFmpeg's configure makes, for the build of upstream
# FFmpeg (itc_recomp/thirdparty/FFmpeg, a submodule) with only what the game's
# data needs: the xma2 decoder (B2 in docs/archived_docs/rexglue-removal.md) and, for the
# movies (docs/archived_docs/native-movies.md), the asf demuxer and the wmv3 and wmav2
# decoders. Keeps them in itc_recomp/thirdparty/ffmpeg-config/<platform>/:
# config.h, config_components.h, libavutil/avconfig.h and ffversion.h,
# libavcodec's codec, parser and bsf lists, libavformat's demuxer, muxer and
# protocol lists, and sources.txt (the .c files the build
# compiles, from a real build). itc_recomp/cmake/ffmpeg.cmake builds from
# them, so configure never runs in the game's build (it can't for the Windows
# cross-compile). Run again after moving the submodule to another release.
#
#   itc_recomp/tools/ffmpeg_config.sh [platform]
#
# With a platform (linux-x86_64, windows-x86_64, windows-x86, linux-aarch64)
# only that one is generated.
#
# Run from the repo root. Needs clang, make, for Windows the xwin SDK
# (itc_recomp/out/xwin-sdk, docs/archived_docs/windows.md; for the 32-bit
# build the x86 one, itc_recomp/out/xwin-sdk-x86, docs/windows.md), and for ARM Linux an aarch64
# sysroot (itc_recomp/out/aarch64-sysroot, docs/archived_docs/arm-port.md). Local paths in config.h's
# FFMPEG_CONFIGURATION (the configure line) are replaced, as the repo is
# public.
set -eu
R=$PWD
SRC=$R/itc_recomp/thirdparty/FFmpeg
OUT=$R/itc_recomp/thirdparty/ffmpeg-config
XWIN=$R/itc_recomp/out/xwin-sdk
XWIN_X86=$R/itc_recomp/out/xwin-sdk-x86
ONLY=${1:-}
ARM_SYSROOT=$R/itc_recomp/out/aarch64-sysroot
[ -f "$SRC/configure" ] || { echo "no $SRC/configure: git submodule update --init" >&2; exit 1; }
WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT

# Only libavutil, libavcodec and libavformat, only those decoders and the
# demuxer (no protocols: the movies' bytes come through our own AVIOContext),
# plain C (no assembly), threads on (FFmpeg's one-time set-up isn't
# thread-safe without them).
COMMON=(--disable-everything --enable-decoder=xma2,wmv3,wmav2 --enable-demuxer=asf
        --disable-programs --disable-doc
        --disable-avdevice --disable-swscale --disable-swresample
        --disable-avfilter --disable-network --disable-autodetect --disable-x86asm
        --disable-inline-asm --disable-debug --enable-static --disable-shared)

generate() {  # <platform> <configure flags...>
  local platform=$1; shift
  [ -z "$ONLY" ] || [ "$ONLY" = "$platform" ] || return 0
  local build=$WORK/$platform
  mkdir -p "$build"
  (cd "$build" && "$SRC/configure" "$@" "${COMMON[@]}" >configure.log 2>&1) ||
    { tail -20 "$build/ffbuild/config.log" >&2; exit 1; }
  make -C "$build" -j"$(nproc)" V=1 >"$build/make.log" 2>&1 ||
    { tail -20 "$build/make.log" >&2; exit 1; }
  local dest=$OUT/$platform
  rm -rf "$dest"
  mkdir -p "$dest/libavutil" "$dest/libavcodec" "$dest/libavformat"
  for f in config.h config_components.h libavutil/avconfig.h libavutil/ffversion.h \
           libavcodec/codec_list.c libavcodec/parser_list.c libavcodec/bsf_list.c \
           libavformat/demuxer_list.c libavformat/muxer_list.c libavformat/protocol_list.c; do
    sed -e "s|$XWIN_X86|<xwin-sdk-x86>|g" -e "s|$XWIN|<xwin-sdk>|g" -e "s|$ARM_SYSROOT|<aarch64-sysroot>|g" -e "s|$R/||g" -e "s|$HOME|~|g" "$build/$f" >"$dest/$f"
  done
  grep -oE '\-o (libavcodec|libavutil|libavformat)/[^ ]+\.o' "$build/make.log" | sed -e 's/^-o //' -e 's/\.o$/.c/' |
    sort -u >"$dest/sources.txt"
  echo "$platform: $(wc -l <"$dest/sources.txt") sources"
}

generate linux-x86_64 --cc=clang --enable-pthreads

WINCC="clang --target=x86_64-pc-windows-msvc -march=x86-64-v2 -Xmicrosoft-windows-sys-root $XWIN"
generate windows-x86_64 --enable-cross-compile --target-os=win64 --arch=x86_64 \
  --cc="$WINCC" --ld="$WINCC -fuse-ld=lld" --ar=llvm-ar --nm=llvm-nm --ranlib=llvm-ranlib \
  --disable-stripping --enable-w32threads

# 32-bit Windows (the XP build, docs/windows.md): SSE3 as the compat build.
WINCC32="clang --target=i686-pc-windows-msvc -march=prescott -Xmicrosoft-windows-sys-root $XWIN_X86"
generate windows-x86 --enable-cross-compile --target-os=win32 --arch=x86 \
  --cc="$WINCC32" --ld="$WINCC32 -fuse-ld=lld" --ar=llvm-ar --nm=llvm-nm --ranlib=llvm-ranlib \
  --disable-stripping --enable-w32threads

# ARM Linux: plain C as on x86 (--disable-asm also leaves out NEON's .S files,
# which sources.txt can't list).
ARMCC="clang --target=aarch64-linux-gnu --sysroot=$ARM_SYSROOT"
generate linux-aarch64 --enable-cross-compile --target-os=linux --arch=aarch64 \
  --cc="$ARMCC" --ld="$ARMCC -fuse-ld=lld" --ar=llvm-ar --nm=llvm-nm --ranlib=llvm-ranlib \
  --enable-pthreads --disable-asm

if grep -rn "/home/\|$WORK" "$OUT"; then
  echo "local paths left in $OUT" >&2
  exit 1
fi
