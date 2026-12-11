#!/bin/bash
# Narrator Suite - instalace pro macOS
cd "$(dirname "$0")" || exit 1

COMP="$HOME/Library/Audio/Plug-Ins/Components"
VST3="$HOME/Library/Audio/Plug-Ins/VST3"

echo ""
echo "Instaluji Narrator Suite..."
mkdir -p "$COMP" "$VST3"

rm -rf "$COMP/Narrator Suite.component" "$VST3/Narrator Suite.vst3"
cp -R "Narrator Suite.component" "$COMP/" || { echo "Chyba při kopírování AU."; read -r -n 1; exit 1; }
cp -R "Narrator Suite.vst3" "$VST3/"      || { echo "Chyba při kopírování VST3."; read -r -n 1; exit 1; }

# soubory stažené z internetu macOS označí karanténou - u pluginu ji odstraníme
xattr -dr com.apple.quarantine "$COMP/Narrator Suite.component" "$VST3/Narrator Suite.vst3" 2>/dev/null

# aby systém znovu načetl seznam AU pluginů
killall -9 AudioComponentRegistrar 2>/dev/null

echo ""
echo "Hotovo. Plugin je nainstalovaný:"
echo "  $COMP/Narrator Suite.component"
echo "  $VST3/Narrator Suite.vst3"
echo ""
echo "Teď otevři Pro Tools, vlož na stopu Blue Cat's PatchWork a v něm vyber Narrator Suite."
echo ""
echo "Stiskni libovolnou klávesu pro zavření okna."
read -r -n 1
