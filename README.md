# Pentaforge 0.10.0 (faze 8, 9 i 10)

Softverski sintisajzer za ličnu upotrebu: C++17, JUCE 9.0.7, CMake. Radno ime.

> **Status:** faze 1 do 7 su kompajlirane i testirane na Windowsu, macOS-u i Linuxu (verzija 0.7.0).
> Faze 8, 9 i 10 su kompajlirane i prolaze automatske testove na Linuxu; stanje za Windows i macOS vidi se u kartici Actions.
> Nije isprobano u pravom DAW-u, niti su preseti provjereni slušanjem.

## Šta radi

- **Dva sloja:** Single ili Dual, podjela 16 glasova, split po klavijaturi i jačini udarca, MIDI kanal, transpozicija i štimovanje po sloju
- **Tri oscilatora po sloju**, svaki kao Virtual Analog (sine, triangle, saw, pulse), Wavetable, Granular, Resonator ili FM Matrix; uz sve idu sub, šum, unison do 8 glasova, drift, wavefolder, saturacija i clip
- **Wavetable:** 13 fabričkih tabela, pozicija sa glatkim prelazom ili koracima, ograničenje spektra, warp (Bend, Formant)
- **Wavetable editor:** crtanje talasa, harmonici, kopiranje i morph frejmova, formule, smooth, normalize, 64/128/256 frejmova, 256 do 2048 uzoraka po frejmu
- **Uvoz i izvoz:** WAV i AIFF, resinteza snimka prema njegovoj visini tona, WAV izvoz sa 2048 uzoraka po frejmu
- **Routing:** veze 1 > 2, 2 > 3 i 1 > 3, svaka kao FM, PM, ring, sync, cross ili Feed (zvuk jednog oscilatora pobuđuje drugi); izlaz kroz filter ili mimo njega
- **Granular:** oblaci zrna ili običan sampler; istezanje bez promjene visine tona, freeze, reverse, nasumičnost, sinhronizacija sa tempom
- **Sampleovi:** WAV i AIFF, pretraživač fajlova, zone po klavijaturi, petlje, rezanje na djelove, prepoznavanje osnovnog tona
- **Resonator:** žica, šipka, ploča, membrana, zvono i slobodan model; udarac, trzaj, batić, šum ili gudalo; povratna sprega
- **FM Matrix:** šest operatora sa sopstvenim odnosom, talasom, fazom i ADSR-om; svaki može modulisati svaki (PM, FM, AM, ring) i samog sebe; 10 gotovih rasporeda; tabela ili sample kao talas operatora
- **Tri filtera po sloju**, 13 modela: LP 12/24/36, HP 12/24, BP, Notch, Comb, Formant, Ladder, State variable, SEM i Diode ladder; drive, ulazni i izlazni nivo, envelope i praćenje klavijature; serijski, paralelno ili dva hibridna rasporeda
- **Šest envelopa po sloju:** AHDSR sa krivinom, petljom i jačinom udarca, ili crtani sa najviše 16 tačaka
- **Šest LFO-a po sloju:** devet oblika uključujući crtani, sinhronizacija sa tempom i mjestom u pjesmi, faza, delay, fade in, one shot, smoothing
- **Modulaciona matrica:** 40 slotova po sloju, 27 izvora i 200 odredišta; svaki slot ima jačinu, polaritet, krivinu, lag i prekidač
- **MPE:** donja, gornja ili obje zone; visina, pritisak i slide za svaku notu, kao izvori u matrici
- **Arpeggiator** po sloju: Up, Down, Up/Down, Random, As played i Chord; 1 do 4 oktave, gate, swing, Hold, Latch, obrasci jačine
- **Sekvencer sa 32 koraka** po sloju: nota, jačina, gate, vjerovatnoća, ratchet, akcenat, glide i fina visina, četiri trake automatizacije, snimanje sa klavijature, čuvanje obrazaca
- **Efekti:** 23 vrste, pet mjesta po sloju i pet za cijeli instrument; redoslijed se mijenja, svaki radi na cijelom zvuku, sredini, stranama ili jednom kanalu
- **Randomize** po djelovima, sa zaključavanjem parametara (desni klik na dugme)
- **Preseti:** 300 fabričkih u devet kategorija, sopstveni bez ograničenja, pretraga, oznake, omiljeni, uvoz, izvoz i poređenje dva zvuka
- MIDI: note, sustain pedala, pitch bend, mod wheel, aftertouch (kanalni i po noti)
- 1429 parametara, čuvanje u projektu, Undo/Redo, bypass, prozor od 50 % do 150 %

Projekti iz ranijih verzija otvaraju se i zvuče isto; uklonjen je samo nečujni DC pomak kod shapera. Sopstvene tabele se čuvaju u samom projektu.
Sampleovi se ne čuvaju u projektu, već samo putanja do njih. Ako neki nedostaje, plugin to javlja i pamti podešavanja.
COLLECT ih kopira u vaš folder, a PACKAGE ih pakuje u jedan `.pentasamples` fajl.

Tabele i sampleovi su u folderima `Pentaforge/Wavetables` i `Pentaforge/Samples`: na Windowsu u `%APPDATA%`,
na macOS-u u `~/Library/Application Support`, na Linuxu u `~/.config`.

Preseti su u folderu `Pentaforge/Presets`, a obrasci sekvencera u `Pentaforge/Patterns`, na istom mjestu kao tabele i sampleovi.

Fabričke presete piše `Tools/make_presets.py` u `Resources/FactoryPresets.txt`. Napravljeni su po receptima i niko ih još nije preslušao.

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
pravi verzije za sva tri sistema, a rezultat se preuzima sa stranice Actions.

## Testovi

    ctest --test-dir build -C Release --output-on-failure

`PentaforgeTests` mjeri zvuk i ponašanje, a `PentaforgeHostTest` učitava gotov VST3 kao što bi to uradio DAW.
Brojanje memorijskih alokacija radi samo na Linuxu (glibc).

## Licenca

JUCE je dostupan pod AGPLv3 ili komercijalnom JUCE licencom. Provjerite uslove prije nego što plugin dijelite s drugima.
