NARRATOR SUITE – NÁVOD
======================

Narrator Suite je plugin pro zpracování hlasu při natáčení a editaci audioknih.
Obsahuje šest modulů v pevném pořadí:

  Pauzy  →  EQ  →  Rezonance  →  Komprese  →  De-esser  →  Limiter

a měření hlasitosti (LUFS, RMS, peak, šum v pauzách) s kontrolou podle ACX.


1. INSTALACE
------------

macOS (Apple Silicon i Intel)
  1. Rozbal Narrator-Suite-Mac.zip.
  2. Dvakrát klikni na „Instalovat (Mac).command“.
     Pokud macOS hlásí, že soubor nelze otevřít: Nastavení systému → Soukromí
     a zabezpečení → dole „Přesto otevřít“ a pak to zopakuj.
  3. Ruční varianta (místo kroku 2): ve Finderu zvol Otevřít → Přejít do složky,
     zadej ~/Library/Audio/Plug-Ins a zkopíruj
       „Narrator Suite.component“ do složky Components,
       „Narrator Suite.vst3“ do složky VST3.
     Pak v aplikaci Terminál spusť:
       xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/Components/"Narrator Suite.component" ~/Library/Audio/Plug-Ins/VST3/"Narrator Suite.vst3"

Windows (64 bit)
  1. Rozbal Narrator-Suite-Windows.zip.
  2. Dvakrát klikni na „Instalovat (Windows).bat“ a povol spuštění jako správce.
     (Pokud Windows zobrazí „Systém Windows ochránil váš počítač“:
     Další informace → Přesto spustit.)
  3. Ruční varianta: zkopíruj složku „Narrator Suite.vst3“ do
     C:\Program Files\Common Files\VST3


2. POUŽITÍ V PRO TOOLS
----------------------

Pro Tools spouští jen pluginy ve formátu AAX. Ten musí podepsat Avid (firma PACE),
což jednotlivec bez smlouvy s Avidem nezíská. Narrator Suite se proto do Pro Tools
vkládá přes „hostitelský“ plugin, který umí uvnitř Pro Tools spouštět VST3/AU:

  • Blue Cat's PatchWork (Blue Cat Audio, cca 99 USD, je i zkušební verze)
  • nebo jiný VST3/AU host pro Pro Tools (např. DDMF Metaplugin)

Postup s PatchWorkem:
  1. Na stopu s hlasem vlož insert Blue Cat's PatchWork.
  2. V PatchWorku klikni na prázdný slot a vyber „Narrator Suite“
     (na Macu klidně AU, na Windows VST3).
     Pokud tam plugin není, nech PatchWork znovu vyhledat pluginy.
  3. Nastavení se ukládá se session Pro Tools.

Latence: Pro Tools ji automaticky vyrovná (ADC). Pokud plugin používáš při
nahrávání s odposlechem přes plugin, vypni moduly Rezonance a Limiter –
pak má plugin nulovou latenci. Aktuální latence je vpravo nahoře.


3. RYCHLÝ START
---------------

  1. Vyber předvolbu (Mužský / Ženský hlas – základ). Je to výchozí bod,
     ne hotové nastavení – vždy dolaď podle hlasu, mikrofonu a místnosti.
  2. Nastav Vstup tak, aby hlas měl špičky kolem −12 až −6 dB.
  3. EQ: ořez basů (70–100 Hz), případně ubrání „bahna“ kolem 200–300 Hz.
  4. Rezonance: hloubka 3–6 dB. „Poslech rozdílu“ ti pustí jen to, co se odebírá –
     má to znít jako tenké pískání, ne jako hlas.
  5. Komprese: poměr 2:1–3:1, měkké koleno, gain reduction obvykle 3–6 dB.
  6. De-esser: zapni „Poslech sykavek“, najdi frekvenci, kde sykavky nejvíc
     vyčnívají, vypni poslech a nastav práh tak, aby útlum byl 3–6 dB jen na sykavkách.
  7. Pauzy: práh těsně nad úrovní ruchu mezi větami, max. útlum −6 až −12 dB.
  8. Limiter: strop −3 dB (ACX). Měl by zasahovat jen výjimečně.
  9. Zkontroluj měření vpravo (tlačítko Reset vynuluje měření).


4. MODULY
---------

PAUZY (expander)
  Ztiší dýchání a ruch mezi frázemi, hlas nechá být.
  Práh, Max. útlum, Poměr, Náběh, Držení (chrání konce slov), Doběh.

EQ (8 pásem, dynamické jako Pro-Q)
  Myší v grafu:
    • tažení bodu = frekvence + zisk (Shift = jemně, u 0 dB se přichytí)
    • kolečko myši nad bodem = šířka (Q)
    • dvojklik na volné místo = nové pásmo, dvojklik na bod = zapnout/vypnout
    • pravé tlačítko na bodu = typ filtru, strmost, dynamika, reset
    • Alt (Option) + tažení = poslech jen oblasti pásma
  Typy: Bell, Low Shelf, High Shelf, Low Cut, High Cut (6–48 dB/okt), Notch.
  Dynamické pásmo: zisk se mění podle síly signálu v pásmu.
    Práh = od jaké úrovně, Rozsah = kam až se zisk posune (záporný = ztlumí),
    Poměr, Náběh, Doběh. V grafu je vidět svislá čárka rozsahu a aktuální
    posun.
  Analyzér: šedá čára = vstup, modrá plocha = výstup (zobrazení se sklonem
  4,5 dB/okt, takže růžový šum vypadá rovně).

REZONANCE (podobně jako soothe)
  Hledá ve spektru místa, která vyčnívají nad okolí (rezonance místnosti,
  mikrofonu, nosovost, ostré tóny) a dynamicky je tlumí. Jednotlivé harmonické
  hlasu ani přirozený sklon spektra nepovažuje za rezonance.
    Hloubka = max. ztlumení, Citlivost = jak malé výčnělky už řeší,
    Ostrost = jak úzké oblasti zpracovává, Náběh/Doběh, Od/Do = rozsah frekvencí,
    Mix, Poslech rozdílu, Rozlišení (Nízká latence / Standard / Vysoké).
  Oranžová křivka nahoře v grafu ukazuje, co se právě tlumí.

KOMPRESE
  Práh, Poměr, Náběh, Doběh, Koleno, Dorovnání, Mix (paralelní komprese).
  Detekce nereaguje na hluboké basy (rachot, pop), aby nepumpovala.

DE-ESSER
  Frekvence, Práh, Max. útlum, Režim (Jen výšky = přirozenější / Celé pásmo),
  Poslech sykavek.

LIMITER
  Strop (výstup ho nikdy nepřekročí – kontroluje se každý vzorek),
  Doběh. Lookahead 1,5 ms.

VSTUP / VÝSTUP
  Zisk před všemi moduly a za nimi (výstupní zisk je před limiterem, takže
  strop platí vždy).


5. MĚŘENÍ
---------

  LUFS M / S / I – momentální (400 ms), krátkodobá (3 s) a integrovaná hlasitost
                   podle EBU R128 / ITU-R BS.1770 (s hradlováním).
  RMS celkem     – průměrná úroveň jako v ACX (digitální ticho se nepočítá).
  Max. peak      – nejvyšší špička od posledního resetu.
  Šum v pauzách  – nejtišší 0,5 s úsek (digitální ticho se nepočítá).
  Zelená = v limitu ACX, červená = mimo (RMS −23 až −18 dB, peak ≤ −3 dB,
  šum ≤ −60 dB).
  „Mono = dual“: u mono stopy přičte k LUFS 3 dB (jako mnoho měřáků u mono souborů).
  Měří se výstup pluginu. Pro měření celé kapitoly přehraj kapitolu od začátku
  po Resetu.
  Kliknutím na sloupcové měřiče vynuluješ zobrazení max. špičky.


6. PŘEDVOLBY A POROVNÁNÍ A/B
----------------------------

  • Výchozí předvolby jsou v rozbalovacím seznamu nahoře.
  • „Uložit…“ uloží vlastní předvolbu do Dokumenty/Narrator Suite/Presets,
    objeví se pak v seznamu pod „Moje předvolby“.
  • A / B: dvě nezávislá nastavení pro porovnání, „A→B“ zkopíruje aktuální
    nastavení do druhé paměti.
  • Nad každým ovladačem se po chvíli objeví nápověda.
  • Dvojklik na knob vrátí výchozí hodnotu. Na hodnotu pod knobem lze kliknout
    a napsat číslo.


7. CO PLUGIN (ZATÍM) NEUMÍ
--------------------------

  Odšumění hlasu pomocí umělé inteligence, odstranění mlaskání (mouth de-click)
  a odstranění dozvuku (dereverb). Na to dál používej iZotope RX / Clarity.
  Modul Pauzy jen ztiší ruch mezi frázemi, šum pod hlasem neodstraní.


8. ŘEŠENÍ PROBLÉMŮ
------------------

  Plugin se v PatchWorku neobjeví
    – zkontroluj, že je ve správné složce (viz Instalace), a nech PatchWork znovu
      vyhledat pluginy. Na Macu spusť příkaz xattr z části Instalace.
  Zvuk je zpožděný při nahrávání
    – vypni Rezonanci a Limiter (nulová latence), nebo nahrávej s přímým odposlechem.
  Při přepnutí Rezonance/Limiteru krátce vypadne zvuk
    – to je v pořádku, mění se tím latence a Pro Tools ji znovu vyrovná.
