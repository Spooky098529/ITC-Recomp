#!/bin/bash
# Makes the aarch64 sysroot for cross-compiling the ARM Linux build here
# (docs/archived_docs/arm-port.md): Ubuntu 22.04's arm64 packages, the same glibc and
# libraries the CI's arm64 job builds against (libstdc++ 13 from the
# toolchain PPA, and build-linux.yml's libraries but the Vulkan SDK), installed in an
# x86 Docker container through multiarch and copied to
# itc_recomp/out/aarch64-sysroot.
#
#   itc_recomp/tools/aarch64_sysroot.sh
#
# Run from the repo root. Needs Docker.
set -eu
OUT=$PWD/itc_recomp/out/aarch64-sysroot
rm -rf "$OUT"
mkdir -p "$OUT"
docker run --rm -v "$OUT:/out" -e HOST_ID="$(id -u):$(id -g)" ubuntu:22.04 bash -c '
set -eu
export DEBIAN_FRONTEND=noninteractive
echo "Acquire::Retries \"5\";" > /etc/apt/apt.conf.d/80-retries
# amd64 from the archive, arm64 from ports.
sed -i "s/^deb /deb [arch=amd64] /" /etc/apt/sources.list
for suite in jammy jammy-updates jammy-security; do
  echo "deb [arch=arm64] http://ports.ubuntu.com/ubuntu-ports $suite main universe" >> /etc/apt/sources.list
done
dpkg --add-architecture arm64
apt-get update -qq
apt-get install -y -qq --no-install-recommends software-properties-common gpg-agent >/dev/null
add-apt-repository -y ppa:ubuntu-toolchain-r/test >/dev/null
apt-get update -qq
apt-get install -y -qq --no-install-recommends \
  libc6-dev:arm64 libstdc++-13-dev:arm64 libgcc-13-dev:arm64 linux-libc-dev:arm64 \
  libgtk-3-dev:arm64 libx11-xcb-dev:arm64 libxss-dev:arm64 \
  libwayland-dev:arm64 wayland-protocols libxkbcommon-dev:arm64 libdecor-0-dev:arm64 \
  libasound2-dev:arm64 libpulse-dev:arm64 libpipewire-0.3-dev:arm64 \
  qt6-base-dev:arm64 libgl-dev:arm64 >/dev/null
mkdir -p /out/usr/lib
cp -a /usr/include /out/usr/
rm -rf /out/usr/include/x86_64-linux-gnu
cp -a /usr/lib/aarch64-linux-gnu /out/usr/lib/
# Merged /usr, as Ubuntu has it, with the loader where libc.so looks for it.
ln -s usr/lib /out/lib
ln -s aarch64-linux-gnu/ld-linux-aarch64.so.1 /out/usr/lib/ld-linux-aarch64.so.1
# The tools of Qt 6.2 (moc and the like, x86 builds: the Qt CMake files want them
# beside the arm64 libraries).
cp -a /usr/lib/qt6 /out/usr/lib/
mkdir -p /out/usr/lib/gcc
cp -a /usr/lib/gcc/aarch64-linux-gnu /out/usr/lib/gcc/
mkdir -p /out/usr/share
cp -a /usr/share/pkgconfig /usr/share/wayland /usr/share/wayland-protocols /out/usr/share/ 2>/dev/null || true
# Symbolic links absolute in the container point into the sysroot here.
find /out -type l | while read -r link; do
  target=$(readlink "$link")
  case $target in /*) ln -sfn "/out$target" "$link.tmp" && rm "$link" && mv "$link.tmp" "$link";; esac
done
chown -R "$HOST_ID" /out
'
# The links now point at /out/...: make them relative to the sysroot.
find "$OUT" -type l | while read -r link; do
  target=$(readlink "$link")
  case $target in /out/*)
    ln -sfn "$(realpath -m --relative-to="$(dirname "$link")" "$OUT${target#/out}")" "$link";;
  esac
done
du -sh "$OUT"
