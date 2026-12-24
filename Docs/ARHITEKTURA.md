# Plan arhitekture

## Imena

| Izvorni dokument | Ovdje |
|---|---|
| Iridium X | Pentaforge |
| Kernels | FM Matrix |
| Particle | Granular |

## Tok signala

    MIDI -> SynthEngine (split, kanal) -> VoiceManager -> 16 x Voice -> volume -> izlaz

    Voice: osc 1, 2, 3 sa vezama -> decimacija -> filter ili direktno -> amp envelope -> volume i pan sloja

- Sve što se glatko mijenja nalazi se u jednom nizu (`Frame`). Sloj ga izglađuje, a glas dodaje svoju modulaciju.
  Novo odredište modulacije je zato samo još jedna pozicija u nizu.
- Ono što ne može da klizi (vrsta filtera, veza, shaper, broj unison kopija) mijenja se iza kratkog utišavanja glasa.
- FM, PM, ring, sync, cross i shaper rade na 4x frekvenciji do 60 kHz, na 2x do 120 kHz, a iznad toga bez povećanja.
- `OscillatorEngine` je interfejs za sve engine-e: `prepare`, `noteOn`, `render`. Novi engine se dodaje
  novom klasom, jednom linijom u `EngineFactory.cpp` i svojom strukturom parametara. `Voice` se ne mijenja.
- Zvuk se računa u dijelovima do 32 uzorka. MIDI događaj počinje na tačnom uzorku.
- Parametri se čitaju jednom po bloku, a zatim izglađuju (5 ms).
- Audio nit ne alocira memoriju, ne zaključava i ne čita fajlove. Sa interfejsom razmjenjuje podatke
  preko atomika i lock-free reda (`Utilities/AudioToGui.h`).

## Pravila koja važe za sve faze

1. **ID parametra je trajan.** Oblik je `a_osc1_wave`: layer, modul, ime. Kasniji parametri dobijaju veći `kVersionHint`.
2. **U DAW ide samo ono što se svira.** Količina modulacije može da se automatizuje. Izvor i odredište slota
   čuvaju se u projektu, ali su označeni kao neautomatizabilni. Isto će važiti za korake sekvencera.
3. **Kontrola postoji tek kad radi.** Test provjerava da svaki parametar ima kontrolu i da mijenja zvuk.
4. **MPE i Dual režim (prijedlog):** kad je MPE uključen, Layer A koristi donju, a Layer B gornju zonu,
   ili oba dijele jednu. Zasebni MIDI kanali po sloju rade samo kad je MPE isključen.

## Procesor

Najveći rizik je broj izvora: 16 glasova x 3 oscilatora = 48, a kod FM Matrix engine-a 288 operatora.

- Unison ima zajedničku gornju granicu za cijeli instrument (`kUnisonBudget`). Kad je dostignuta, nove note
  dobijaju manje kopija; note koje već zvuče se ne mijenjaju.
- Granular dobija zajednički fond zrna fiksne veličine.
- Resonator ograničava broj modova prema visini tona i opterećenju.
- Oversampling se koristi samo tamo gdje nastaju novi harmonici: sync, FM, wavefolding, zasićenje.
- Test performansi se izvršava u svakoj fazi.

## Faze

| Faza | Sadržaj | Izmjena u odnosu na dokument |
|---|---|---|
| 1 | Osnova, parametri, GUI okvir, svirljiv glas | **Urađeno.** Uključeni su i osnovni filter i envelope |
| 2 | Layer A/B, tri oscilatora, routing, cijeli Virtual Analog, osnova modulacije | **Urađeno.** Modulacija pomjerena iz faze 7 |
| 3 | Wavetable i editor | **Urađeno.** Stranica se pravi uz engine |
| 4 | Granular i uvoz sampleova | **Urađeno.** |
| 5 | Resonator | **Urađeno.** Dodata je i veza Feed |
| 6 | FM Matrix | **Urađeno.** Podešavanja operatora čuvaju se u projektu, van parametara |
| 7 | Svi modeli filtera, 6 envelopa i 6 LFO-a po sloju, cijela matrica | **Urađeno.** MPE izvori i sekvencer dolaze u matricu sa fazom 8, efekti sa fazom 9 |
| 8 | MPE, arpeggiator, sekvencer | **Urađeno.** |
| 9 | Efekti, randomize, preseti | **Urađeno.** |
| 10 | Optimizacija, završni testovi, sve platforme | Testovi, mjerenje i popravke su urađeni. **Ostaje:** proba u DAW-u i slušanje preseta |

## Wavetable

- `CyclicEngine` sadrži sve što dijele engine-i sa jednim ciklusom: unison, FM, PM, sync, sub, šum, shaper.
  `VirtualAnalogEngine` i `WavetableEngine` samo čitaju ciklus.
- `Wavetable` je tabela za uređivanje. Frejmovi su nepromjenljivi i dijele se, pa je korak za Undo jeftin.
- `WavetableBank` je ista tabela pripremljena za sviranje: 21 verzija svakog frejma, u koracima od pola oktave.
  Zauzima oko 0,15 MB po frejmu, odnosno oko 10 MB za 64 i 40 MB za 256 frejmova. Ista tabela u više oscilatora dijeli memoriju.
- `WavetableStore` predaje tabele audio niti bez zaključavanja. Audio nit označi šta koristi, a stare tabele se brišu
  izvan nje, tek kad oznaka nestane.

## Granular i sampleovi

- `GranularEngine` radi u dva režima: Grains i Sampler. Sub, šum i shaper dijeli sa ostalim engine-ima (`OscillatorColour`).
- `SampleMap` je lista zona jednog oscilatora. Nepromjenljiva je i ima svoj broj, po kome glas prepoznaje zamjenu.
- `SampleAudio` drži zvuk i četiri verzije na pola frekvencije, pa sviranje do četiri oktave naviše ne pravi aliasing.
- `SampleStore` predaje mape audio niti na isti način kao `WavetableStore`.
- Zrna: najviše 24 po oscilatoru jednog glasa i 384 za cijeli instrument (`kGrainBudget`). Kad se granica dostigne,
  nova zrna se preskaču.
- Veze: FM mijenja brzinu čitanja, PM pomjera mjesto čitanja, a Sync pokreće zrno (ili sampler ispočetka) u svakom
  ciklusu oscilatora koji upravlja.

## Resonator

- `ModalModel` računa od čega se tijelo sastoji: visinu, jačinu i trajanje svakog moda. Nema stanja, pa ga koristi i prikaz.
- `ResonatorEngine` drži do 48 modova. Svaki je par brojeva koji se okreće i smanjuje, pa je stabilan pri svakoj promjeni.
- Zvono ima parove modova na razmaku od 0,17 %. Otud njihanje tona, kao kod pravog zvona.
- Povratna sprega je ograničena: izlaz jednog oscilatora nikad ne prelazi dvostruki uobičajeni nivo.
- Najviše 1536 modova za cijeli instrument (`kModeBudget`). Preko toga nove note dobijaju manje modova.
- Mjesto udarca, Hardness i Excitation djeluju kad udarac nastane, a kod gudala i veze Feed stalno.

## FM Matrix

- `FmPatch` opisuje šest operatora i 6 x 6 veza. To je 132 broja po oscilatoru, pa nisu parametri za automatizaciju.
  Čuvaju se u projektu i imaju Undo. Parametri su Depth, Feedback, Env Time, Spread i šest nivoa operatora.
- `FmPatchStore` predaje te vrijednosti audio niti bez zaključavanja. Svaka promjena se u zvuku glatko prelazi.
- Operatori se računaju od 6 ka 1. Veza sa višeg na niži broj nema kašnjenja i računa se u blokovima.
  Veza sa nižeg na viši kasni 4 uzorka na povećanoj frekvenciji (oko 0,02 ms), pa su i zatvorene petlje moguće.
- Engine uvijek radi sa povećanom frekvencijom uzorkovanja. Zalutale komponente su ispod -100 dB u testu sa tri operatora u nizu.

## Sviranje: MPE, arpeggiator, sekvencer

- `MpeZones` zna koji kanal pripada kojoj zoni. Glas uzima izraze sa svog kanala i sa glavnog kanala zone. Kad se tipka pusti, zadržava posljednje vrijednosti.
- `LayerSequencer` sadrži arpeggiator i sekvencer jednog sloja. Radi na audio niti i javlja koliko uzoraka ima do sljedećeg događaja,
  pa `SynthEngine` dijeli blok baš na tom mjestu. Note zato počinju tačno na svom uzorku.
- Dok pjesma svira, mreža koraka pripada pjesmi. Inače počinje sa prvom tipkom.
- Note koje pravi sekvencer imaju svoj broj, pa ih gasi samo on, a ne puštanje iste tipke.
- `SharedStore` čuva veće skupove podataka u projektu i daje ih audio niti bez zaključavanja.

## Efekti

- `FxChain` ima pet `FxSlot` mjesta. Svako mjesto ima sve porodice efekata i jednu zajedničku memoriju, pa promjena efekta ne alocira.
  Memorija se čisti u djelovima, dok se zvuk stiša i vrati.
- Šest kontrola ima položaj od 0 do 1. `FxInfo` kaže šta položaj znači za svaki efekat, a isti opis koriste zvuk, ekran, Randomize i preseti.
- Efektima sloja iz matrice upravlja najnovija nota tog sloja.
- Lanac se odmara kad ništa ne ulazi i ništa ne odzvanja.
- Memorija: oko 12 MB na 48 kHz i 47 MB na 192 kHz za svih 15 mjesta.

## Preseti i Randomize

- Preset je isti zapis kao projekat, bez podešavanja instrumenta: jačina, štim, polifonija, opseg pitch benda i MPE ostaju kakvi jesu.
- Jačina fabričkih preseta je ujednačena mjerenjem (`Tools/preset_levels.txt`, vidi `Tools/make_presets.py`).
- `FactoryPresets` čita tekst ugrađen u plugin. `FactorySamples` računa zvukove za Granular iz formula, pa fabričkim presetima ne trebaju fajlovi.
- Učitavanje preseta i Randomize su po jedan korak za Undo.

## Poznata ograničenja faza 8 i 9

- MPE zone se biraju u SYSTEM; poruke kojima ih kontroler sam podešava (MCM) i opseg benda preko RPN-a se ne čitaju.
- Arpeggiator miruje dok sekvencer svira note.
- Sekvencer sa više pritisnutih tipki prati posljednju.
- Start „Song“ traži sat domaćina; u Standalone verziji koristite „Keys“.
- Glavni efekti se ne mogu modulisati iz matrice, ali se mogu automatizovati iz DAW-a.

## Filteri i modulacija

- `Filter` je jedan stereo filter bilo kog modela, a `FilterBank` tri filtera sa rasporedom. Prikaz na ekranu mjeri taj isti kod.
- Filteri koji prave nove tonove (Ladder, SEM, Diode ladder ili bilo koji sa Drive) rade na povećanoj frekvenciji uzorkovanja.
  Ostali rade na običnoj, pa projekti iz ranijih verzija zvuče isto.
- Ladder i Diode ladder rješavaju povratnu spregu bez kašnjenja. Na punoj rezonanci sviraju sami, tačno na frekvenciji Cutoff.
- `ModShapes` čuva crtane envelope i LFO oblike u projektu, sa Undo. Audio nit ih čita bez zaključavanja.
- `ActiveSlots` jednom po bloku nalazi slotove koji nešto rade, pa prazni slotovi, envelopi i LFO ne troše procesor.
- Izvor Audio level je jačina samog glasa prije filtera.

## Poznata ograničenja faze 7

- Tip envelopa (AHDSR ili Points) mijenja se od sljedeće note.
- Envelope koji ništa ne koristi stoji. Ako se poveže dok nota traje, kreće od početka u tom trenutku.
- Model filtera ima više izbora nego ranije. Ako je u DAW-u snimljena automatizacija tog izbora iz verzije 0.6 ili starije, treba je snimiti ponovo.
- LFO rate u matrici djeluje po noti, pa slobodni LFO tada više nije isti za sve note.

## Poznata ograničenja faze 6

- Pojedinačni odnosi, envelopi i veze operatora ne mogu se automatizovati niti modulisati, već samo parametri navedeni iznad.
- Unison i drift ne djeluju na FM Matrix.
- Tri oscilatora sa svih šest operatora u petlji, na 16 glasova, najteži su slučaj u cijelom instrumentu.
- Samo operatori koji su zaista u petlji računaju se u kratkim nizovima; ostali idu cijeli blok odjednom (od verzije 0.10.1).

## Poznata ograničenja faze 5

- Oblik modova prema mjestu udarca je za membranu i zvono pojednostavljen, bez punog fizičkog proračuna.

## Poznata ograničenja faze 4

- Grain Sync prati tempo domaćina, ali se odbrojava od početka note, ne od takta u DAW-u.
- Unison, drift i početna faza ne djeluju na Granular; umjesto njih služe Density, Spread i Scatter.
- Zona se bira samo po visini tona, ne i po jačini udarca. Sample može trajati najviše tri minuta.

## Poznata ograničenja faze 3

- Formant warp pravi najviše neželjenih komponenti, do oko -55 dB na visokim notama.
- Uvoz čita najviše jedan minut snimka. Resinteza traži zvuk sa jasnom visinom tona između 30 i 2000 Hz.

- Hard sync ima najviše neželjenih komponenti, do oko -67 dB na visokim notama (ostalo je ispod -70 dB).
- Kod cross modulacije povratni signal kasni četiri interna uzorka (oko 0,02 ms).
- „Independent Output“ za sada znači izlaz mimo filtera. Zasebni izlazi prema DAW-u dolaze kasnije.
- Nema limitera: glasni akordi preko 0 dB klipuju u standalone verziji (u DAW-u ostaje prostor).
