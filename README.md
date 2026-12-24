# RØDSNITT

Et fysikkbasert arenaspill i C++ for én til fire spillere. Verden er et tresnitt i svart blekk på pergament.
Det eneste som har farge, er blodet og det folk har inni seg.

![Halshogging i Gropa](docs/bilder/kamp.jpg)

**[Spill i nettleseren](https://davelul.github.io/physics-melee/)** (Chrome, Edge eller Firefox på en datamaskin med mus).

## Slik spiller du

**Sikt og klikk.** Våpenet hogger der du sikter. Dra musa idet du klikker for å velge retning på hogget. Hold knappen inne,
så følger klingen musa så lenge du vil. Blir ringen rundt siktet tykk, er fienden innen rekkevidde. Farten, vekten og eggen
avgjør hva som skjer der bladet treffer.

Vil du heller at klingen følger musa hele tiden, velger du «Fri klinge» under Innstillinger → Styring.

| Tast | Handling | Håndkontroll |
|---|---|---|
| Mus | Sikt og snu deg | Høyre stikke |
| Venstre museknapp | Hogg der du sikter, hold for å føre klingen selv, eller spenn buen og slipp | RT |
| Høyre museknapp | Blokker | LT |
| Hjul, midtknapp eller F | Stikk | RB |
| WASD, Shift, Mellomrom | Gå, spring, hopp | Venstre stikke, L3, A |
| Ctrl eller C (bare C i nettleseren) | Unna! | B |
| Q | Spark | Y |
| E | Ta opp våpen, hjelp en venn på beina | X |
| 1 2 3 | Bytt våpen | Styrekors |
| Alt (hold) | Bare se deg rundt | LB |
| G / Esc | Slipp våpenet / pause | / Start |

### Sammen

* **I nettleseren:** velg «Lag et rom for venner», trykk «Kopier lenke» i forrommet og send lenken. Vennene klikker på
  den og er med. De kan også skrive inn romkoden for hånd.
* **Delt skjerm (Windows-versjonen):** spiller 1 har mus og tastatur, spiller 2 har håndkontroll.
* **På nett (Windows-versjonen):** den ene velger «Lag nettspill», de andre «Bli med i nettspill». Spill på samme nettverk dukker opp i lista
  av seg selv. Over internett skriver vennene inn adressen som vises i lobbyen. Spillet prøver å åpne UDP-port 27777 i
  ruteren selv (UPnP) mens du er vert, og lukker den igjen etterpå. Virker ikke det, må porten åpnes for hånd.

## Hva som er inni

* Kroppene er massive. Hvert snitt viser hud, fett, muskler, bein, hjerne, lunger, lever og tarmer der de faktisk ligger.
* Kutt går langs planet klingen fulgte. Går energien tom, blir det et åpent sår i stedet.
* Mister noen en arm, er armen borte. Ryker sener, bein eller ryggrad, slutter det som er nedenfor, å virke.
* Folk dør av blodtap, hjerte-, hjerne- og ryggskader, ikke av at en stolpe er tom.
* Rustning får bulker, deformeres og går i stykker. Klubber og hammere er svaret på plate.
* 69 våpen, 41 rustningsdeler, 52 relikvier, 10 klasser, 11 fiendetyper med tre bosser, og 8 arenaer.
* All grafikk, lyd og musikk lages av koden. Det finnes ingen ressursfiler.

## Bygg selv

Krever CMake 3.22+ og en C++20-kompilator. Avhengighetene (raylib, Jolt Physics, ENet, earcut) lastes ned automatisk.

```
cmake -S . -B build
cmake --build build --config Release --target roedsnitt
```

Fra Linux til Windows: legg til `-DCMAKE_TOOLCHAIN_FILE=cmake/mingw.cmake`. Tester: bygg alt og kjør `ctest --test-dir build`.

Nettleserversjonen trenger [Emscripten](https://emscripten.org) 7:

```
emcmake cmake -S . -B build-web -G Ninja
cmake --build build-web --target rs_page
python3 -m http.server -d build-web/web
```

Oppbygningen er forklart i [docs/ARKITEKTUR.md](docs/ARKITEKTUR.md).
