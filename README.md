# Pentaforge 0.2.0 (faza 2)

Softverski sintisajzer za ličnu upotrebu: C++17, JUCE 9.0.7, CMake. Radno ime.

## Šta radi

- **Dva sloja:** Single ili Dual, podjela 16 glasova, split po klavijaturi i jačini udarca, MIDI kanal, transpozicija i štimovanje po sloju
- **Tri oscilatora po sloju** (Virtual Analog): sine, triangle, saw, pulse, sub, šum, unison do 8 glasova, drift, wavefolder, saturacija, clip
- **Routing:** veze 1 > 2, 2 > 3 i 1 > 3, svaka kao FM, PM, ring, sync ili cross; izlaz kroz filter ili mimo njega
- **Filter i ADSR** po sloju
- **Modulacija:** drugi envelope, jedan LFO i 8 slotova po sloju, 8 izvora i 38 odredišta
- MIDI: note, sustain pedala, pitch bend, mod wheel, aftertouch (kanalni i po noti)
- 222 parametra, čuvanje u projektu, Undo/Redo, bypass, prozor od 50 % do 150 %

Projekti sačuvani sa verzijom 0.1.0 otvaraju se i zvuče isto.

## Šta još ne postoji

Wavetable, Granular, Resonator, FM Matrix, ostali filteri, MPE, arpeggiator, sekvencer, efekti, randomize i preseti.
U interfejsu ih nema dok ne prorade. Raspored je u `Docs/ARHITEKTURA.md`.

## Kompajliranje

Potrebni su Git i CMake 3.22 ili noviji. JUCE se preuzima sam pri prvom pokretanju.

**Windows 10/11:** instalirajte Visual Studio sa paketom „Desktop development with C++“,
pa u „Developer PowerShell“ prozoru:

    cmake -S . -B build
    cmake --build build --config Release --parallel 4

Kopirajte `build\Pentaforge_artefacts\Release\VST3\Pentaforge.vst3`
u `C:\Program Files\Common Files\VST3`.

**macOS:** instalirajte Xcode, pa u Terminalu:

    cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64" -DPENTAFORGE_INSTALL_PLUGIN=ON
    cmake --build build --parallel 4

VST3 i AU se sami kopiraju u `~/Library/Audio/Plug-Ins`.

**Linux (Debian/Ubuntu):**

    sudo apt install build-essential cmake git libasound2-dev libfreetype-dev libfontconfig1-dev \
        libx11-dev libxext-dev libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev
    cmake -S . -B build -DPENTAFORGE_INSTALL_PLUGIN=ON
    cmake --build build --parallel 4

VST3 se kopira u `~/.vst3`. Bez ALSA paketa standalone verzija se preskače.

**Bez lokalnog kompajliranja:** stavite projekat u GitHub repozitorijum. `.github/workflows/build.yml`
pravi verzije za Windows i Linux, a rezultat se preuzima sa stranice Actions.

## Testovi

    ctest --test-dir build -C Release --output-on-failure

`PentaforgeTests` mjeri zvuk i ponašanje, a `PentaforgeHostTest` učitava gotov VST3 kao što bi to uradio DAW.
Brojanje memorijskih alokacija radi samo na Linuxu (glibc).

## Licenca

JUCE je dostupan pod AGPLv3 ili komercijalnom JUCE licencom. Provjerite uslove prije nego što plugin dijelite s drugima.
