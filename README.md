# Narrator Suite

Plugin pro zpracování hlasu při natáčení a editaci audioknih (macOS AU/VST3, Windows VST3).

**Stažení:** sekce [Releases](https://github.com/taberyfoto/narrator-suite/releases/latest) – soubory `Narrator-Suite-Mac.zip` a `Narrator-Suite-Windows.zip`.

**Návod (instalace, Pro Tools, ovládání):** [docs/NAVOD.md](docs/NAVOD.md)

Moduly: Pauzy (expander) → dynamický EQ (8 pásem) → potlačení rezonancí → komprese → de-esser → limiter, plus měření LUFS / RMS / peak / šumu s kontrolou ACX.

Pro Tools načítá jen podepsané pluginy AAX, proto se Narrator Suite v Pro Tools používá přes hostitelský plugin (např. Blue Cat's PatchWork).

---

Technické poznámky: postaveno na JUCE 9 (AGPLv3). Každý commit do `main` automaticky sestaví plugin pro macOS (universal) a Windows, spustí testy DSP (`tests/dsp_tests.cpp`), testy načtení pluginu jako v DAW (`tests/host_test.cpp`) a na Macu validaci `auval`, a vydá nový release.
