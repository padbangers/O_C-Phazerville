---
name: phazerville-applet
description: Regeln und Ablauf für neue oder geänderte Hemisphere-/Quadrants-Applets in der Phazerville-Firmware (O_C / O.R.N.8), so dass djphazer sie upstream übernehmen kann. Verwenden, wenn ein Applet geplant, geschrieben, getestet, dokumentiert oder für einen Upstream-PR vorbereitet wird.
---

# Phazerville-Applets

Die Regeln stammen aus dem Review von Phazerville (djphazer) zu BeatCount (Dezember 2026). BeatCount (`software/src/applets/BeatCount.h`) ist das Referenzbeispiel, an dem man alles ablesen kann.

## Repo und Branches
- **Repo:** `/Volumes/Daten/Development/Ornaments & Crime`. Remote `origin` ist djphazer/O_C-Phazerville, dorthin **nie** pushen. Remote `padbangers` ist unser Fork.
- **Basis ist `origin/main-dev`.** Dort integriert Phazerville, und auch Octopus ist dort.
- **Branch `octopus`** ist unsere Firmware: `main-dev`, BeatCount, Handbücher, Preview-Tools, `build-orn8.sh`. `main-dev` wird hineingemergt, nicht rebased, damit Release-Tags und Links gültig bleiben.
- **Upstream-Branch:** Für jedes Applet ein sauberer Branch von `origin/main-dev`, z. B. `beatcount` im Worktree `/Volumes/Daten/Development/octopus-beatcount`. Er enthält **nur**:
  - die Applet-Datei,
  - die zwei Zeilen in `applets/_config.h`,
  - `docs/_applets/<Name>.md` mit Bildern,
  - den Eintrag in `docs/App-and-Applet-Index.md`.

  Keine Handbücher, keine Tests, kein Octopus.

## 1. Eine Datei pro Applet
- Alles gehört in `software/src/applets/<Name>.h`: Logik, Zeichenroutinen und Applet-Klasse. Keine separaten Core- oder Helper-Header.
- Gemeinsame Logik, die man testen will, steht in einem `namespace <name> { … }` vor der Klasse und ist frei von Firmware-Abhängigkeiten.
- Eine Desktop-Preview darf diesen Namespace mitbenutzen, über `#ifndef <NAME>_CORE_ONLY` um die Klasse. Das gibt es **nur auf `octopus`**, im Upstream-Branch kommt der Guard weg.

## 2. `constexpr` + `static_assert` statt externer Tests
- **Keine Host-Unit-Tests** (`software/test/...`) für Upstream. Stattdessen:
  - Zähler, Zustandsautomaten, Regeln und Layout-Rechnungen als `constexpr` schreiben (C++17, gnu++17).
  - Am Ende des Namespace stehen `static_assert`s mit sprechenden Meldungen. Bricht die Logik, baut die Firmware nicht.
- **Test-Helfer** sind `constexpr`-Funktionen, die eine Kopie des Zustands nehmen und zurückgeben: `Clocks(c, n)`, `Idle(c, ticks)`, `Reset(c)`. Zeichenroutinen testet man mit einem `constexpr`-„Recorder“ anstelle der Graphics-Klasse.
- **Grenzen der Auswertung:** clang bricht bei etwa 1 Mio. Schritten pro Ausdruck ab, gcc verträgt mehr. Lange Zeitspannen nicht Tick für Tick simulieren, sondern den Zustand direkt setzen, z. B. `ticks_since_clock = StopTicks() - 1`, und dann einen Tick laufen lassen.
- **Kein `static`-Local** in `constexpr`-Funktionen. Tabellen gehören als `static constexpr` in den Namespace.
- **Prüfen, ob die Asserts greifen:** Fehler absichtlich einbauen (per `sed` in eine Kopie) und kompilieren. Jede Änderung, die das Verhalten ändert, muss scheitern.
  - Schnelltest ohne Firmware: den Namespace extrahieren, `#define <NAME>_UI constexpr inline __attribute__((always_inline))` voranstellen und `clang++ -std=c++17 -fsyntax-only` laufen lassen.
  - Zusätzlich mit `~/.platformio/packages/toolchain-gccarmnoneeabi-teensy/bin/arm-none-eabi-g++ -std=gnu++17` prüfen.

## 3. Einstellungen gehören in die Applet-UI
- **Standard:** Alle Parameter sind normale Applet-Parameter: Cursor-Positionen mit `MoveCursor`, `EditMode()`, `gfxStartCursor`/`gfxEndCursor`, `SetLabel`.
- **Zu viele Parameter für eine Seite?** Dann eine **zweite Seite**: Steht der Cursor jenseits der ersten Parameter, zeichnet `View()` die Einstellungsseite statt der Hauptansicht (siehe `BeatCount::DrawSettings`). Andere Applets lösen das ähnlich, z. B. `TwoRings`.
- **Das Framework nicht anfassen:** `HemisphereApplet.h/.cpp`, `Quadrants.h` und `HSClockManager.h` nicht für ein einzelnes Applet erweitern.
- **Applet-Menü (Config-Seite) ist nicht verboten, braucht aber eine Begründung.** Sinnvoll ist es, wenn Einstellungen wirklich zur I/O-Konfiguration gehören, selten gebraucht werden oder auf keine Applet-Seite passen. Phazerville findet die Idee gut und überlegt, so etwas ins Core-API aufzunehmen. Wenn wir es brauchen:
  1. Zuerst prüfen und dem User sagen, warum eine zweite Seite nicht reicht.
  2. Die API generisch und klein halten. Unser früherer Entwurf war `HemisphereApplet::GetConfigItems()`: ein virtueller Aufruf, eine statische Tabelle, höchstens 4 Einträge, 3-Zeichen-Werte (siehe Git-Historie, Commit `8d51fb03`).
  3. Die Framework-Änderung als **eigenen Commit bzw. PR** getrennt vom Applet einreichen, damit das Applet auch ohne sie übernommen werden kann.
  4. Vorher mit Phazerville abstimmen, z. B. auf Discord.

## 4. Firmware-Details
- **Registrierung:** In `applets/_config.h` das `#include` (alphabetisch) und `DeclareApplet<Name, ID, CAT_…>` eintragen. Als ID eine freie aus dem Kommentar „unused ID's“ nehmen und den Kommentar anpassen. Eine ID nie wiederverwenden, wenn sie schon in Presets steckt.
- **RAM1 ist knapp:**
  - UI-Funktionen und alles, was nicht zeitkritisch ist, außerhalb der Klasse definieren und mit `FLASHMEM` markieren. `FLASHMEM` wirkt nur bei Funktionen, die außerhalb der Klasse definiert sind. In der Klasse definierte Funktionen sind implizit inline und landen trotzdem im RAM.
  - Auch den Controller (ISR) im Flash halten, wenn es geht, wie BitBeat und BeatCount.
  - Kontrolle mit `arm-none-eabi-nm`: Adressen `0x000…` liegen im RAM, `0x60…` im Flash. Nach jedem Build `RAM1 … free for local variables` vergleichen.
- **Drawing-Templates** mit `inline __attribute__((always_inline))`, damit sie im FLASHMEM-`View()` landen. Section-Attribute an Template-Instanzen gehen mit LTO verloren.
- **Speichern:** `OnDataRequest`/`OnDataReceive` mit `Pack`/`Unpack` in 64 Bit.
  - Neue Felder hinten anhängen.
  - Alte Presets müssen sinnvoll laden: Eine 0 in einem neuen Feld muss den Standardwert ergeben, notfalls mit einer Kodierung wie `SaveOutB`/`LoadOut` in BeatCount.
  - Die Kodierung per `static_assert` prüfen.
- **Reihenfolge beim Preset-Laden:** Quadrants ruft zuerst `OnDataReceive` aller Applets auf und lädt **danach** die Clock-Setup-Daten (PPQN, Clock-Zustand). Werte aus `HS::clock_m` deshalb nicht nur in `OnDataReceive` oder `View()` übernehmen, sondern im `Controller()` auf Änderungen prüfen (siehe `applied_ppqn` in BeatCount). `View()` läuft nur, wenn der Slot sichtbar ist.
- **Clock-Eigenheiten:**
  - `Clock(n)` liefert bei laufender interner Clock und gesetztem Multiplikator die internen Tocks statt des Eingangs.
  - `Gate(n)` liest immer den Eingang.
  - `clock_m.auto_reset` ist nach `Start()` genau einen ISR-Tick aktiv und ruft dann `Reset()` aller Applets auf.
  - Clock Setup startet eine „armed“ Clock beim ersten Sync-Puls.
- **`SetHelp()`:** Labels haben höchstens 7 Zeichen, Extra-Zeilen höchstens 21.

## 5. Doku
- **Applet-Doku:** `docs/_applets/<Name>.md` (Jekyll-Front-Matter `layout: default`) mit Bildern in `docs/images/<Name>*.png|gif` und einem Eintrag in `docs/App-and-Applet-Index.md`.
- **Handbücher (nur Fork):** `manual/<name>/manual.html` (DE) und `manual-en.html` (EN). Daraus mit Chrome headless PDFs erzeugen:

  ```sh
  "/Applications/Google Chrome.app/Contents/MacOS/Google Chrome" --headless=new --disable-gpu --no-pdf-header-footer --print-to-pdf=X.pdf file://$PWD/manual.html
  ```

  Danach eine Seite mit `pdftoppm` rendern und ansehen.

## 6. Bauen und Prüfen
- **Das Laufwerk ist exFAT:** macOS legt `._*`-Dateien an. Der Compiler liest sie als Quellcode, und in `.git` erzeugen sie „non-monotonic index“-Fehler. Vor jedem Build `find . -name '._*' -delete` ausführen; `build-orn8.sh` macht das selbst.
- **Firmware für O.R.N.8:** `./build-orn8.sh` baut T41, dann T41_audio, dann T41_MTP und erzeugt `software/o_C-phazerville-<version>_T41-<commit>.hex`.
- **Nur prüfen:** `cd software && pio run -e T41`.
- **Neuer Worktree:** Zuerst `git submodule update --init`, sonst fehlt `TeensyVariablePlayback.h`.
- **Vor dem Flashen:** Dem User den Ordner zeigen (`open -R <hex>`) und auf Backup / Restore der Presets hinweisen.
- **Upstream-Branch:** Er muss auf aktuellem `origin/main-dev` bauen. Pushen nur nach `padbangers`. Den PR an djphazer nur auf Wunsch des Users öffnen.
