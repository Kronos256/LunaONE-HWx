#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-only
# LunaONE for KNULLI (Anbernic RG35XX Plus and the other H700 handhelds).
# Copy this file, the "lunaone" folder and the "images" folder into the Ports
# folder (/userdata/roms/ports), then update the games list: LunaONE appears in
# Ports with its picture and description.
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

# The Ports list shows LunaONE's picture and description: the entry of
# LunaONE.sh in EmulationStation's gamelist.xml. It is written before the game,
# and again after it. EmulationStation keeps its own copy of the list: when it
# reloads the list after a game, it first saves its entry for LunaONE (the play
# count changed), without the picture, then reads the file. So the entry is
# written again after that first reload and the list reloaded once more, which
# EmulationStation then reads and keeps. What happens goes to
# lunaone/gamelist.log.
update_list() {
  command -v python3 > /dev/null 2>&1 || { echo "$(date) no python3"; return; }
  python3 "$DIR/gamelist.py" "$HERE"
  result=$?
  echo "$(date) before the game: $result (0 written, 1 already there)"
}
update_list >> "$DIR/gamelist.log" 2>&1

cd "$DIR" || exit 1
./LunaONE > "$DIR/lunaone.log" 2>&1

later='sleep 5
  round=0
  while [ $round -lt 4 ]; do
    round=$((round + 1))
    python3 "$1/gamelist.py" "$2"
    result=$?
    echo "$(date) after the game, round $round: $result (0 written, 1 already there)"
    if [ $round -gt 1 ] && [ $result = 1 ]; then echo "$(date) the entry stayed after the reload"; exit 0; fi
    reloaded=no
    for host in 127.0.0.1 localhost; do
      if curl -s -f -m 5 "http://$host:1234/reloadgames" > /dev/null 2>&1; then reloaded=yes; break; fi
    done
    echo "$(date) list reloaded: $reloaded"
    [ $reloaded = yes ] || exit 0
    sleep 6
  done'
if command -v python3 > /dev/null 2>&1; then
  if command -v setsid > /dev/null 2>&1; then
    ( setsid sh -c "$later" sh "$DIR" "$HERE" >> "$DIR/gamelist.log" 2>&1 & )
  else
    ( sh -c "$later" sh "$DIR" "$HERE" >> "$DIR/gamelist.log" 2>&1 & )
  fi
fi
