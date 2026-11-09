# ADR-0007: Statyczny viewer 3D bez zależności

Status: zaakceptowane (2026-11-08)

## Kontekst
E4 potrzebuje widoku 3D satelitów użytych w danej epoce. Opcje: CesiumJS, three.js lub własna projekcja na canvas.

## Decyzja
Solver eksportuje JSON (`--json`, `src/export/`), a `scripts/make_viewer.py` osadza go w jednym pliku HTML, renderowanym przez ok. 100-liniowy skrypt canvas 2D z własnym obrotem/projekcją.
- CesiumJS: najlepszy glob, ale wymaga CDN lub dołączonej biblioteki ~10 MB i, dla map, tokenu dostępu. Odrzucone: viewer ma działać offline i być odtwarzalny wyłącznie z repozytorium.
- three.js: z CDN lub dołączony (~1 MB). Odrzucone: zależność dla szkieletowej sfery i kilkudziesięciu punktów.
- Własna projekcja na canvas: wybrana. Rzut ortogonalny, bez perspektywy. Ziemia to wypełniony dysk z wielokątami lądów Natural Earth 110m (domena publiczna, 5091 punktów, `viz/land_110m.json`, tworzone przez `scripts/make_land.py`); wierzchołki na ukrytej półkuli są przesuwane na brzeg tarczy i łączone łukami, więc częściowo widoczne kontynenty pozostają zamknięte. Satelity za tarczą są przyciemnione, a ich linia widzenia nie jest rysowana; poza tym brak obsługi przesłaniania (jeziora i wyspy poniżej skali 110m nie są pokazane).
JSON jest stabilnym interfejsem; eksporter Cesium/CZML można dodać bez dotykania solvera.

## Konsekwencje
- `SatInfo` niesie teraz pozycję ECEF satelity użytą w rozwiązaniu (zmiana addytywna).
- Viewer to migawka eksportowanych epok (stride), nie strumień; doba przy stride 10 to 0,47 MB.
- Poprawność renderowania sprawdzana okiem na zrzucie ekranu, nie testami automatycznymi (specyfikacja E4).
