#!/bin/bash
# Narrator Suite - podepsani AAX pluginu nastroji PACE (macOS)
# Pred spustenim: zapoj USB klic iLok, vypln podepisovani.txt
cd "$(dirname "$0")" || exit 1
pause() { echo ""; echo "Stiskni libovolnou klavesu pro zavreni okna."; read -r -n 1; }

val() { grep -E "^$1=" podepisovani.txt 2>/dev/null | head -1 | cut -d= -f2- | sed 's/[[:space:]]*$//'; }
PACE_ACCOUNT="$(val PACE_ACCOUNT)"
PACE_WCGUID="$(val PACE_WCGUID)"
SIGNID="$(val SIGNID_MAC)"

if [ -z "$PACE_ACCOUNT" ] || [ -z "$PACE_WCGUID" ] || [ -z "$SIGNID" ]; then
    echo "V souboru podepisovani.txt chybi PACE_ACCOUNT, PACE_WCGUID nebo SIGNID_MAC."
    pause; exit 1
fi

WRAPTOOL="$(command -v wraptool)"
if [ -z "$WRAPTOOL" ]; then
    WRAPTOOL="$(ls /Applications/PACEAntiPiracy/Eden/Fusion/Versions/*/bin/wraptool /Applications/PACEAntiPiracy/Eden/Fusion/*/bin/wraptool 2>/dev/null | sort -V | tail -1)"
fi
if [ -z "$WRAPTOOL" ] || [ ! -x "$WRAPTOOL" ]; then
    echo "Nenasel jsem program wraptool. Nainstaluj nastroje PACE Eden (Fusion), ktere ti posle PACE."
    pause; exit 1
fi

IN="Narrator Suite.aaxplugin"
OUTDIR="Podepsano"
OUT="$OUTDIR/Narrator Suite.aaxplugin"
if [ ! -d "$IN" ]; then
    echo "Ve slozce chybi \"$IN\"."
    pause; exit 1
fi
mkdir -p "$OUTDIR"
rm -rf "$OUT"

echo "Podepisuji Narrator Suite (ucet $PACE_ACCOUNT)..."
read -r -s -p "Heslo k uctu iLok: " ILOKPW; echo ""
"$WRAPTOOL" sign --verbose --account "$PACE_ACCOUNT" --password "$ILOKPW" --wcguid "$PACE_WCGUID" \
    --signid "$SIGNID" --in "$IN" --out "$OUT"
STATUS=$?
unset ILOKPW
if [ $STATUS -ne 0 ]; then
    echo ""
    echo "Podepisovani se nepovedlo (kod $STATUS). Zkopiruj vypis vyse a posli ho Claudovi."
    pause; exit 1
fi

echo ""
echo "Kontrola podpisu:"
"$WRAPTOOL" verify --verbose --in "$OUT"

echo ""
echo "Hotovo. Podepsany plugin je ve slozce \"$OUTDIR\"."
echo "Na kazdem pocitaci ho nainstalujes skriptem \"Instalovat AAX (Mac).command\"."
pause
