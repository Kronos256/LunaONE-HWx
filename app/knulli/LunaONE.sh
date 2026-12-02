#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-only
# LunaONE for KNULLI (Anbernic RG35XX Plus and the other H700 handhelds).
# Copy this file and the "lunaone" folder into the Ports folder
# (/userdata/roms/ports), then update the games list: LunaONE appears in Ports.
HERE="$(cd "$(dirname "$0")" && pwd)"
DIR="$HERE/lunaone"
cd "$DIR" || exit 1
chmod +x ./LunaONE 2>/dev/null

# Sign-in, settings and logs stay in the folder, on the SD card.
export LUNAONE_DATA_DIR="$DIR/data"
mkdir -p "$LUNAONE_DATA_DIR"

# KNULLI usually gives the built-in controls to SDL. Otherwise PortMaster,
# when installed, knows them; and LunaONE reads EmulationStation's own.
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

cd "$DIR" || exit 1
./LunaONE > "$DIR/lunaone.log" 2>&1

# The Ports list shows LunaONE's picture and description. EmulationStation
# saves that list when a game ends, so they are added just after, out of its
# way, then the list is reloaded (KNULLI's local web API, as Batocera's).
lang=$(sed -n 's/^system.language=//p' /userdata/system/batocera.conf 2>/dev/null | head -n 1)
update='sleep 5; python3 "$1/gamelist.py" "$2" "$3" && curl -s -m 5 http://127.0.0.1:1234/reloadgames > /dev/null 2>&1'
if command -v python3 > /dev/null 2>&1; then
  if command -v setsid > /dev/null 2>&1; then
    ( setsid sh -c "$update" sh "$DIR" "$HERE" "$lang" > /dev/null 2>&1 & )
  else
    ( sh -c "$update" sh "$DIR" "$HERE" "$lang" > /dev/null 2>&1 & )
  fi
fi
