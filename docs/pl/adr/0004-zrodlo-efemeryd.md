# ADR-0004: Źródło efemeryd do walidacji orbit i dla solvera

Status: przyjęta (2026-11-08)

## Kontekst
Pierwsze porównanie orbit dla całej doby użyło pliku nawigacyjnego stacji (`BOR100POL..._GN.rnx`): dla 1029 z 3072 par
satelita-epoka z SP3 (33 %) nie było poprawnej efemerydy. Przyczyna: plik stacji zawiera tylko efemerydy zdekodowane przez
odbiornik, więc satelita poniżej horyzontu BOR1 ma luki (np. G08 ma toe 367200, potem 388800). To własność danych, nie błąd parsera.

## Decyzja
- Walidacja orbit i zegara (F2) używa **złożonego pliku rozgłoszeniowego IGS** `BRDC00IGS_R_<rrrrdoy>0000_01D_MN.rnx`
  (połączone dane wielu stacji), tylko rekordy GPS: 452 rekordy, pokryte wszystkie 32 satelity.
- Solver (F3) domyślnie użyje tego samego pliku, bo rozwiązanie pozycji potrzebuje wszystkich widocznych satelitów, a RTKLIB
  zwykle uruchamia się z takim plikiem; plik GN stacji pozostaje opcją.
- Pliki mieszane (multi-GNSS) są parsowane przez pomijanie rekordów spoza GPS (test na prawdziwym pliku 10,8 MB: zostaje 452 rekordy GPS).
- Dane testowe to wyciąg tylko GPS z oryginalnym nagłówkiem i nietkniętymi rekordami GPS (`scripts/make_test_slice.py`).

## Konsekwencje
Po pierwszym (niepełnym) przebiegu nie zmieniano progów, tylko źródło danych. Pierwszy wynik zapisano w dzienniku agenta.
