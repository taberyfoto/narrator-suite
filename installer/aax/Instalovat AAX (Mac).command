#!/bin/bash
# Narrator Suite - instalace AAX pluginu pro Pro Tools (macOS)
cd "$(dirname "$0")" || exit 1
pause() { echo ""; echo "Stiskni libovolnou klavesu pro zavreni okna."; read -r -n 1; }

SRC="Podepsano/Narrator Suite.aaxplugin"
if [ ! -d "$SRC" ]; then
    SRC="Narrator Suite.aaxplugin"
    echo "Pozor: podepsana verze neexistuje, instaluji NEPODEPSANOU verzi."
    echo "Ta funguje jen v Pro Tools Developer, ne v beznem Pro Tools."
    echo ""
fi

DEST="/Library/Application Support/Avid/Audio/Plug-Ins"
echo "Instaluji Narrator Suite do: $DEST"
echo "(macOS se zepta na heslo spravce pocitace)"
sudo mkdir -p "$DEST" || { pause; exit 1; }
sudo rm -rf "$DEST/Narrator Suite.aaxplugin"
sudo cp -R "$SRC" "$DEST/" || { echo "Kopirovani se nepovedlo."; pause; exit 1; }
sudo xattr -dr com.apple.quarantine "$DEST/Narrator Suite.aaxplugin" 2>/dev/null

echo ""
echo "Hotovo. Spust Pro Tools - Narrator Suite najdes v insertech v kategorii Dynamics."
pause
