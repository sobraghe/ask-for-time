#!/bin/sh
# Builds build/Ask-for-Time.nro and the zip to extract on the SD card.
# Needs devkitPro (devkitA64, libnx, switch-tools), python3 and zip. Every NX_* variable can be overridden.
set -e
cd "$(dirname "$0")"; ROOT=$PWD; OUT=$ROOT/build; TMP=$OUT/tmp; mkdir -p "$TMP"
VERSION=0.5.0-beta.2; AUTHOR=sobraghe; NAME=Ask-for-Time

: "${DEVKITPRO:=/opt/devkitpro}"
: "${NX_LIBNX:=$DEVKITPRO/libnx}"
: "${NX_TOOLS:=$DEVKITPRO/tools/bin}"
: "${NX_CC:=$DEVKITPRO/devkitA64/bin/aarch64-none-elf-gcc}"
ARCH="-march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE"
: "${NX_CFLAGS:=$ARCH -O2 -ffunction-sections -fdata-sections -D__SWITCH__ -I$NX_LIBNX/include}"
: "${NX_LINK:=nx_link}"                     # called as: $NX_LINK out.elf objects...
nx_link() { o=$1; shift; "$NX_CC" -specs="$NX_LIBNX/switch.specs" $ARCH -Wl,--gc-sections "$@" -L"$NX_LIBNX/lib" -lnx -lm -o "$o"; }

OBJ=""
for f in main invio rete aggiorna novita grafica canale bl_relay bl_relay_nx bl_app bl_kv bl_link_conf bl_net bl_trace mqtt_client mqtt_packet uecc/uECC; do
    o="$TMP/$(basename "$f").o"; "$NX_CC" $NX_CFLAGS -DVERSIONE="\"$VERSION\"" -Isource -c "source/$f.c" -o "$o"; OBJ="$OBJ $o"
done
$NX_LINK "$TMP/app.elf" $OBJ
"$NX_TOOLS/nacptool" --create "Ask for Time" "$AUTHOR" "$VERSION" "$TMP/app.nacp"
"$NX_TOOLS/elf2nro" "$TMP/app.elf" "$OUT/$NAME.nro" --icon="$ROOT/icon.jpg" --nacp="$TMP/app.nacp"
mkdir -p "$TMP/sd/switch/$NAME"; cp "$OUT/$NAME.nro" "$TMP/sd/switch/$NAME/"
(cd "$TMP/sd" && zip -qFSr "$OUT/$NAME.zip" switch)
case $VERSION in *-beta.*) CHANNEL=preview;; *) CHANNEL=stable;; esac
echo "$CHANNEL $VERSION $(wc -c < "$OUT/$NAME.nro" | tr -d ' ') $(sha256sum "$OUT/$NAME.nro" | cut -d' ' -f1)"   # the line for updates.txt
