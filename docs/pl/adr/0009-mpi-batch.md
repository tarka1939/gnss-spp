# ADR-0009: Wsad MPI po stacjach-dobach

Status: przyjęta (2026-11-08)

## Kontekst
E3 wymaga równoległego przetwarzania wielu stacji/dób, ze skalowaniem i uczciwymi uwagami o I/O. Jedna stacja-doba trwa ~0,3 s, z czego ~45 % to parsowanie RINEX i zapis CSV.

## Opcje
| Opcja | Zalety | Wady |
|---|---|---|
| Równoległość po epokach w jednym pliku (OpenMP/MPI) | Przyspiesza pojedynczy przebieg | Epoki są tanie (~0,1 ms); parsowanie zostaje szeregowe; więcej kodu w solverze |
| MPI po zadaniach (jedna stacja-doba na zadanie) | Brak komunikacji w trakcie pracy; solver nietknięty; CLI i wsad dzielą `runFile` | Równoległość ograniczona liczbą zadań |
| Osobne procesy uruchamiane skryptem | Brak zależności od MPI | Brak badania skalowania programu MPI; brak zebranych czasów |

## Decyzja
MPI po zadaniach. Harmonogram static (`i mod P`) i dynamic (jednostronny licznik atomowy na randze 0); ranga 0 zbiera czasy zadań przez `MPI_Reduce` do CSV podsumowania. Błędy nie zatrzymują innych zadań; kod wyjścia != 0. MPI jest opcjonalne w CMake. Wynik jest równy wynikowi szeregowego CLI bajt w bajt (przetestowane).

MPI jest inicjalizowane z `MPI_THREAD_MULTIPLE`, bo ranga 0 uruchamia wątek pomocniczy w harmonogramie dynamic: MS-MPI nie ma asynchronicznego postępu, więc żądania jednostronne do rangi, która liczy, są obsługiwane dopiero, gdy wejdzie ona w MPI. Wątek pomocniczy blokuje się w barierze na zduplikowanym komunikatorze, utrzymując silnik postępu. Zmierzony efekt: sprawność silna przy 16 rangach 0,13 bez, 0,46 z wątkiem (specs/E3.md). Rangę koordynatora z komunikacją punkt-punkt rozważono i odrzucono, bo marnuje jedną rangę.

## Konsekwencje
- Skalowanie ogranicza liczba zadań (tu 16), a przy 16 rangach SMT/przepustowość; udział I/O (45-52 %) ogranicza zyski.
- Obejście wątkiem pomocniczym dotyczy implementacji bez asynchronicznego postępu; w innych jest nieszkodliwe, ale zbędne.
- CI instaluje OpenMPI, żeby test MPI działał także tam.
