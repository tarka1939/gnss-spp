# ADR-0005: Wagi obserwacji i strategia iteracji solvera

Status: przyjęta (2026-11-08)

## Kontekst
Ważona metoda najmniejszych kwadratów wymaga wariancji każdej pseudoodległości. Autor nie narzucił wyboru, a specyfikacja F3 zostawiła schemat wag otwarty.
Pierwszy przebieg całej doby pokazał też, że kolejność „maska elewacji” i „modele atmosfery” ma znaczenie (patrz Konsekwencje).

## Opcje wag
1. **Równe wagi.** Najprościej; satelita na 10° liczy się tak samo jak zenitalny, choć jego błędy wielodrogowości, troposfery i jonosfery są kilkukrotnie większe.
2. **Wariancja zależna od elewacji `σ² = a² + b²/sin²(el)`.** Standardowy model; wymaga stałych `a`, `b` dobranych przez nas (wolne parametry).
3. **Składniki wariancji z RTKLIB** (`pntpos.c`): `0,09(1 + 1/sin el) + 0,09 (bias kodu) + (0,5·I)² + (0,3/(sin el + 0,1))²`.

## Decyzja
Domyślnie opcja 3 (`Weighting::RtklibLike`); opcja 1 pozostaje dostępna (`--equal-weights`) i jest wierszem ablacji F5.
Powód: RTKLIB jest wyrocznią F3. Przy tych samych wagach pozostałe różnice między programami pochodzą z implementacji (orbita, zegar, Sagnac, iteracja),
a to właśnie ma testować porównanie. Własne stałe `a`, `b` to dwa parametry, których nie da się uzasadnić bez dopasowywania do wyniku, a projekt tego zabrania.
Nie przejęte: składnik wariancji efemerydy (URA) i test chi-kwadrat reszt z RTKLIB; oznaczone jako otwarta kwestia.

## Strategia iteracji
- Stan `(x, y, z, c·dt_r)`; punkt startowy dowolny, także środek Ziemi.
- Modele atmosfery i maska elewacji są liczone dopiero, gdy iterat jest blisko Ziemi (|r| > 6200 km, |h| < 100 km); w środku Ziemi kąty geodezyjne i elewacje nie mają sensu.
- Od tego momentu satelity poniżej maski w *bieżącym iteracie* są pomijane w danej iteracji (jak w RTKLIB). Po zbieżności satelity poniżej maski w *zbieżnym* położeniu są usuwane na stałe i układ rozwiązywany jest ponownie, aż zestaw się ustabilizuje.
- Czas nadania: `t_sv = t_tag − P/c`, `t_tx = t_sv − dt_sv`; błąd zegara odbiornika siedzi w `P` i nie wpływa na obliczenie czasu.

## Konsekwencje
- Pierwsza wersja nakładała maskę dopiero po zbieżności. W 4 z 2880 epok satelita blisko horyzontu dostawał opóźnienie Saastamoinena
  `~1/sin(el)` (setki metrów), a iteracja oscylowała ±5 km (brak zbieżności w 10 ani 30 iteracjach). Poprawione maskowaniem w każdej iteracji;
  test regresji w `tests/unit/test_solver.cpp`.
- DOP liczony z geometrii bez wag (`(GᵀG)⁻¹` w lokalnym ENU), niezależnie od wyboru wag.
