# ADR-0006: Galileo E1 i solver wielosystemowy

Status: zaakceptowane (2026-11-08)

## Kontekst
E2 dodaje Galileo E1 do solvera GPS L1 C/A. Galileo używa tej samej keplerowskiej parametryzacji (postać z Tabeli 20-IV IS-GPS-200, Galileo OS SIS ICD), ale z własnymi stałymi, własnymi konwencjami opóźnienia grupowego i własnym przesunięciem skali czasu względem GPS (kilka ns, pomijane; tydzień Galileo w RINEX równa się tygodniowi GPS).

## Decyzje
1. **Jeden typ efemerydy.** `GpsEphemeris` niesie `sys`, `tgd`, `tgd2` i `dataSource`; różnią się tylko stałe: mu = 3,986004418e14 (GPS 3,9860050e14), F relatywistyczne = -4,442807309e-10 s/sqrt(m) (GPS -4,442807633e-10), to samo Omega-kropka-e. Odrzucone: `std::variant` dwóch typów (zduplikowany kod Keplera, brak korzyści: wzory są identyczne).
2. **Rekordy I/NAV, opóźnienie E1-E5b.** Dla E1 (jedna częstotliwość) zegar jest poprawiany BGD(E1,E5b) z rekordów I/NAV (bit 0 w `dataSource`), używane są tylko zdrowe rekordy (`(health & 7) == 0`). RTKLIB bierze BGD(E1,E5a) z tego samego rekordu RINEX. Oba BGD różnią się o około 1 ns (około 0,3 m), a E1-E5b odpowiada odniesieniu zegara I/NAV; różnica RMS 0,31 m do RTKLIB nie wzrosła po dodaniu Galileo.
3. **ISB jako piąta niewiadoma.** `P_gal = rho + c dt_r + ISB - c dt_sv + I + T`: wiersze Galileo mają 1 w kolumnie zegara i w kolumnie ISB. ISB jest estymowane w każdej epoce, tylko gdy dostępne są co najmniej 2 satelity Galileo i co najmniej 5 satelitów łącznie; w przeciwnym razie Galileo jest pomijane w danej iteracji (pojedynczy satelita Galileo zostałby pochłonięty przez ISB i nie niesie informacji). Odrzucone: stałe ISB z kalibracji (niedostępne; byłoby to dostrojenie) i filtr ISB typu błądzenie losowe (wymaga modelu dynamiki; inna architektura solvera, patrz ADR-0003).
4. **Atmosfera.** Klobuchar ze współczynnikami GPS i ten sam model Saastamoinena dla E1 (ta sama częstotliwość co L1; jak w RTKLIB). NeQuick-G nie jest zaimplementowany.
5. **Obserwacje.** Pseudoodległość E1 to `C1X` (E1 B+C), z zapasowym `C1C`. Galileo jest czytane tylko na żądanie (`--galileo`), więc przebiegi GPS-only pozostają identyczne co do bitu.
6. **DOP** pozostaje nieważonym, 4-parametrowym DOP geometrycznym po wszystkich użytych satelitach; ISB nie wchodzi do niego (lekko optymistyczny, zaznaczone).

## Konsekwencje
- Zachowanie GPS-only bez zmian: wszystkie testy F3 zielone, te same liczby.
- Brak wyroczni SP3 dla orbit Galileo (rapid IGS jest tylko GPS): orbita Galileo jest walidowana względem `eph2pos` z RTKLIB (wartości wzorcowe w `tests/unit/test_galileo.cpp`), a rozwiązanie pozycji względem RTKLIB GPS+GAL, więc błąd wspólny obu implementacji nie zostałby wykryty.
- Wyniki: docs/pl/specs/E2.md.
