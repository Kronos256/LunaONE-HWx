#!/bin/sh
# Builds the small static FFmpeg that the KNULLI program links.
#
# It keeps the H.264 decoder (software, on the H700) and adds the V4L2 Request
# API decoder used by the Hantro VPU of the RK3566 (hardware). The patch is
# ROCKNIX's v4l2-request series, the one their own FFmpeg package uses.
#
# Run on Debian 12 arm64 (glibc 2.36), with:
#   sudo apt-get install build-essential git pkg-config curl xz-utils \
#     libdrm-dev libudev-dev
# The build needs Linux UAPI headers with the stateless H.264 controls, plus
# libdrm and libudev; Debian 12's 6.1 headers are enough. Configure decides
# what it can build, and the check below fails loudly if the hardware decoder
# was left out, instead of shipping a software-only build silently.
set -eu

version=9.0
url="https://ffmpeg.org/releases/ffmpeg-${version}.tar.xz"
sha256=7f607a00dd0d28a729d5a4811205812eef01cf6ef6155025febb6f36a9062d52
patch_url="https://raw.githubusercontent.com/ROCKNIX/distribution/7dfbc53d186c62fa35abdf21543966f0419ebc6b/packages/multimedia/ffmpeg/patches/v4l2-request/0001-v4l2-request.patch"
patch_sha256=afd04c202c27081c355d8d34b58a52c4141de26433007e27ed6e0d2093d10d3c

build_dir=${LUNAONE_FFMPEG_BUILD:-"$PWD/build/ffmpeg"}
prefix=${LUNAONE_FFMPEG_PREFIX:-"$HOME/ffmpeg-static"}
source_dir="$build_dir/ffmpeg-$version"
patch_file="$build_dir/v4l2-request.patch"

mkdir -p "$build_dir"

if [ ! -f "$build_dir/ffmpeg-$version.tar.xz" ]; then
    echo "Downloading FFmpeg $version..."
    curl -fL "$url" -o "$build_dir/ffmpeg-$version.tar.xz"
fi
echo "$sha256  $build_dir/ffmpeg-$version.tar.xz" | sha256sum -c -

if [ ! -d "$source_dir" ]; then
    echo "Extracting FFmpeg $version..."
    tar -xJf "$build_dir/ffmpeg-$version.tar.xz" -C "$build_dir"
fi

if [ ! -f "$patch_file" ]; then
    echo "Downloading the V4L2 Request patch..."
    curl -fL "$patch_url" -o "$patch_file"
fi
echo "$patch_sha256  $patch_file" | sha256sum -c -

if [ ! -f "$source_dir/.lunaone-v4l2-request" ]; then
    echo "Applying the V4L2 Request patch..."
    # ROCKNIX's series expects their configure flags around one hunk; reduced
    # context applies it to the pristine tarball instead.
    git -C "$source_dir" apply -C1 "$patch_file"
    touch "$source_dir/.lunaone-v4l2-request"
fi

cd "$source_dir"
./configure --prefix="$prefix" --enable-static --disable-shared --enable-pic \
    --disable-programs --disable-doc --disable-debug --disable-everything \
    --enable-decoder=h264 --enable-parser=h264 \
    --enable-hwaccel=h264_v4l2request --enable-v4l2-request \
    --enable-libdrm --enable-libudev \
    --disable-avdevice --disable-avformat --disable-avfilter \
    --disable-swresample --disable-postproc --disable-network --disable-autodetect

for symbol in CONFIG_V4L2_REQUEST CONFIG_LIBDRM CONFIG_LIBUDEV; do
    if ! grep -q "^#define $symbol 1$" config.h; then
        echo "error: $symbol is disabled: the FFmpeg build would have no hardware H.264." >&2
        echo "Install libdrm-dev and libudev-dev, and use Linux UAPI headers with the stateless H.264 controls." >&2
        exit 1
    fi
done
for symbol in CONFIG_H264_DECODER CONFIG_H264_PARSER CONFIG_H264_V4L2REQUEST_HWACCEL; do
    if ! grep -q "^#define $symbol 1$" config_components.h; then
        echo "error: $symbol is disabled: the FFmpeg build would have no hardware H.264." >&2
        exit 1
    fi
done

make -j"$(nproc)"
make install

echo
echo "FFmpeg $version with h264_v4l2request installed in $prefix"
echo "Configure LunaONE with -DLUNAONE_FFMPEG_PREFIX=$prefix"
