#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-only
# LunaONE-HWx for KNULLI handhelds (the fork of LunaONE with RK3566 H.264
# hardware decoding). Copy this file and the "Luna-HWx" folder into the Ports
# folder of the SD card and update the games list: it appears under Ports.
#
# It is the stock LunaONE.sh with one thing that matters for the controls: it
# lets the system give SDL its controller mapping (EmulationStation/PortMaster
# and ROCKNIX's gamecontrollerdb). SDL's built-in layout has A/B and X/Y the
# other way round, so without this step the face buttons come out swapped.
HERE="$(cd "$(dirname "$0")" && pwd)"
DIR="$HERE/Luna-HWx"
cd "$DIR" || exit 1
chmod +x ./LunaONE 2>/dev/null

# Sign-in, settings and logs stay in the folder, on the SD card.
export LUNAONE_DATA_DIR="$DIR/data"
mkdir -p "$LUNAONE_DATA_DIR"

# KNULLI usually gives the built-in controls to SDL. Otherwise PortMaster, when
# installed, knows them; and ROCKNIX exports the system SDL database through
# /etc/profile. EmulationStation also exports SDL_GAMECONTROLLERCONFIG_FILE, but
# PortMaster's own mapping is the one the stock build uses, so run the same step
# and test only the inline SDL_GAMECONTROLLERCONFIG, exactly like LunaONE.sh.
if [ -z "$SDL_GAMECONTROLLERCONFIG" ]; then
  for folder in /opt/system/Tools/PortMaster /opt/tools/PortMaster \
      "${XDG_DATA_HOME:-$HOME/.local/share}/PortMaster" /userdata/roms/ports/PortMaster /roms/ports/PortMaster; do
    if [ -f "$folder/control.txt" ]; then
      controlfolder="$folder"
      . "$folder/control.txt" > /dev/null 2>&1
      get_controls > /dev/null 2>&1
      break
    fi
  done
fi

: "${XDG_RUNTIME_DIR:=/var/run/0-runtime-dir}"
: "${WAYLAND_DISPLAY:=wayland-1}"
: "${SDL_VIDEODRIVER:=wayland}"
: "${SDL_AUDIODRIVER:=pulseaudio}"
export XDG_RUNTIME_DIR WAYLAND_DISPLAY SDL_VIDEODRIVER SDL_AUDIODRIVER

exec ./LunaONE >> "$DIR/lunaone.log" 2>&1
