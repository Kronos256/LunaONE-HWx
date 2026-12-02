#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Gives LunaONE its picture and description in KNULLI's Ports list: the entry
# of LunaONE.sh in EmulationStation's gamelist.xml, beside it. Every other
# entry stays as it is, and a list that cannot be read is left alone.
# Usage: gamelist.py <ports folder> [language]. Exits 0 when the list changed.
import os
import sys
import tempfile
import xml.etree.ElementTree as ET

DESCRIPTIONS = {
    "fr": "LunaONE lance vos jeux Amazon Luna sur la console : la bibliothèque de Google TV, "
          "la connexion par QR code et les parties en streaming. Projet indépendant, non affilié à "
          "Amazon. Pour sortir : MENU, ou SELECT + START maintenus une seconde.",
    "en": "LunaONE plays your Amazon Luna games on this handheld: the Google TV library, "
          "QR code sign-in and streamed games. An independent project, not affiliated with Amazon. "
          "To leave: MENU, or SELECT + START held for a second.",
}
PICTURE = "./lunaone/LunaONE-image.png"


def main():
    if len(sys.argv) < 2:
        return 2
    ports = sys.argv[1]
    language = sys.argv[2] if len(sys.argv) > 2 else ""
    path = os.path.join(ports, "gamelist.xml")
    if os.path.exists(path):
        try:
            tree = ET.parse(path)
        except (ET.ParseError, OSError):
            return 1
        root = tree.getroot()
        if root.tag != "gameList":
            return 1
    else:
        root = ET.Element("gameList")
        tree = ET.ElementTree(root)

    game = None
    for entry in root.findall("game"):
        where = (entry.findtext("path") or "").strip()
        if where in ("./LunaONE.sh", "LunaONE.sh") or where.endswith("/LunaONE.sh"):
            game = entry
            break
    if game is None:
        game = ET.SubElement(root, "game")
        ET.SubElement(game, "path").text = "./LunaONE.sh"

    changed = False

    def put(key, value, replace):
        nonlocal changed
        node = game.find(key)
        if node is None:
            node = ET.SubElement(game, key)
        elif not replace and (node.text or "").strip():
            return
        if node.text != value:
            node.text = value
            changed = True

    # The name may have been changed on the handheld; the rest is LunaONE's.
    put("name", "LunaONE", False)
    put("desc", DESCRIPTIONS["fr" if language.lower().startswith("fr") else "en"], True)
    put("image", PICTURE, True)
    put("thumbnail", PICTURE, True)
    put("developer", "KazaR-RooT", False)
    put("publisher", "LunaONE", False)
    put("genre", "Cloud gaming", False)
    if not changed:
        return 1

    if hasattr(ET, "indent"):
        ET.indent(tree)
    handle, temporary = tempfile.mkstemp(prefix=".gamelist-", suffix=".xml", dir=ports)
    try:
        with os.fdopen(handle, "wb") as file:
            tree.write(file, encoding="utf-8", xml_declaration=True)
        os.replace(temporary, path)
    except OSError:
        try:
            os.unlink(temporary)
        except OSError:
            pass
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
