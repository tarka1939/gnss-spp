# Dziennik agenta

## 2026-11-08 – szkielet F0
- Przeczytałem handoff i uzgodniłem decyzje z autorem (C++, BOR100POL, rozszerzenia E1–E5 w zakresie po F5, dokumentacja en/pl).
- Zainstalowałem MSYS2 GCC 16.2, CMake 4.4.4 i Ninja przez winget/pacman (za zgodą autora).
- Błąd: pierwsze wywołanie `python` trafiło w skrót Microsoft Store z `PATH`; prawdziwy Python 3.11 jest w
  `C:\Users\krzys\AppData\Local\Programs\Python\Python311\`. Autor zwrócił uwagę, przeszedłem na pełną ścieżkę.
- Zbudowałem szkielet, test dymny przechodzi, pobrałem i sprawdziłem BOR100POL 2026 DOY 288
  (2880 epok, jest `C1C`, są `GPSA/GPSB`).
- Spike (orbita): `fetch_data.py` pobiera teraz także SP3 (rapid; final jeszcze nieopublikowany dla DOY 288).
  Najpierw testy, potem `src/orbit/`. G08 vs SP3, 8 epok: 1,44–1,71 m 3D, tolerancja 5 m ustalona wcześniej.
  Napisałem `docs/en|pl/explain/orbit.md` z 6 pytaniami kontrolnymi. Wyjaśnienie „APC vs środek masy” dla ok. 1,5 m
  to oczekiwanie, jeszcze niezweryfikowane (wymaga rozkładu na radial/along/cross w F2). Uwaga do parsera:
  identyfikator satelity w nav RINEX może mieć postać `G 8` (PRN dopełniony spacją).
- Potknięcie procesowe: w przejściu przez spike'a podałem odpowiedź na pytanie kontrolne 1 w tym samym akapicie co pytanie
  (zauważył autor). Kolejne pytania: odpowiedź tylko w zwijanej sekcji / po odpowiedzi autora.

## 2026-11-08 (noc, autonomicznie) – F1 i F2
- Autor poszedł spać („kontynuuj autonomicznie”). Zasady, których przestrzegałem: bez commitów, bez pusha, nie zaliczałem bramki F2.
- Parser F1: najpierw testy (czas, wycinek obs, przypadki brzegowe, nav, mieszany nav, obcięty rekord, regresja całej doby),
  potem `src/rinex/`, `src/common/time`. Niezależne liczby z `scripts/rinex_stats.py` (2880 epok, 31358 C1C, 219 rekordów nav stacji)
  zgadzają się z parserem C++. Poprawione błędy: własny źle sformatowany nagłówek w teście (szerokości F14.4) oraz komentarz,
  który „zjadł” znak `+` w pliku testu.
- F2: napisałem specyfikację z progami PRZED uruchomieniem (`docs/pl/specs/F2.md`). Pierwszy przebieg na całą dobę: statystyki orbity
  w porządku, ale 1029/3072 próbek bez efemerydy, bo plik nav stacji ma luki. Progów nie ruszałem; zmieniłem źródło danych na
  złożony plik BRDC IGS (ADR-0004). Wynik: orbita RMS 3D 1,83 m, max 4,23 m; zegar RMS 0,22 m; średnia radialna −1,38 m.
- `-Replace` w PowerShellu z `\n` w apostrofach wstawił dosłowne `\n` do pliku źródłowego (zepsuło build); naprawione narzędziem Edit.
- Do zrobienia przez autora: (1) przejście spike'a orbity, (2) przeczytanie `explain/orbit.md` i `explain/clock.md` i odpowiedź na pytania,
  potem wpis potwierdzenia tutaj, który zamknie bramkę F2, (3) zgoda na utworzenie prywatnego repo na GitHubie i push.
- Tylko przygotowanie F3 (bez kodu solvera): sklonowałem RTKLIB (tomojitakasu/RTKLIB master) do ignorowanego przez git `tools/`, zbudowałem
  `rnx2rtkp` MinGW gcc, napisałem `oracle/rtklib.conf` (pierwsza konfiguracja nie działała: nieobsługiwany `pos1-snrmask` i brak pliku anten;
  poprawione), uruchomiłem na całej dobie (2880 rozwiązań). Współrzędne referencyjne z SINEX IGS20 przez `scripts/ref_position.py`.
  **Uwaga:** pobrałem `IGS20.snx.gz`, nie sprawdziwszy wcześniej rozmiaru; miał 334 MB. Wyciągnąłem BOR1, zostawiłem mały JSON
  i usunąłem duży plik. Poziom RTKLIB względem pozycji referencyjnej: RMS poziomy 0,95 m, pionowy 2,00 m. Progi F3 są ustalone w
  `docs/pl/specs/F3.md`, zanim powstał jakikolwiek kod solvera.
- Celowo nie rozpoczęte: solver F3 (za bramką).

## 2026-11-08 – bramka F2
- Autor potwierdził w czacie („przeczytałem”), że przeczytał `explain/orbit.md` i `explain/clock.md`. Wpis zrobił agent na polecenie
  autora; **bramka F2 zaliczona.** Autor poprosił też, by nie pytać o trywialne tematy i pracować autonomicznie do końca projektu,
  chyba że pojawi się bloker; otwarte kwestie tylko zaznaczam, nie dopytuję.
- Autor poprosił o utworzenie repozytorium na GitHubie (prywatnego). Zrobione w tej samej sesji, patrz niżej.
- Otwarte: przejście spike'a orbity razem z autorem przed rozbudową modułu.
- Otwarte: zgoda autora na utworzenie prywatnego repo na GitHubie i push (dowód CI dla F0).
- Bramki autora (F2, F3) jeszcze nie osiągnięte.

## 2026-11-08 (autonomicznie) – naprawa CI i F3
- CI pierwszego pusha nie przeszło: `.gitignore` miał `data/`, co ignorowało też `tests/data/` (fixtury nigdy nie trafiły do repo). Zakotwiczyłem reguły (`/data/`, `/out/`, `/tools/`), dodałem `.gitattributes` (LF). W chwili zapisu trwał ponowny przebieg.
- F3, najpierw testy, z wartościami wzorcowymi z samego RTKLIB (mały harness w C zlinkowany z `rtkcmn.c`, niezatwierdzany): Klobuchar, Saastamoinen, ecef2pos, satazel, dops. Potem `src/geo`, `src/corrections`, `src/solver`, `addSeconds`, CLI `gnss_spp`, `scripts/compare_solutions.py`.
- Pierwszy przebieg całej doby: 2876/2880 epok; 4 bez zbieżności (oscylacja ±5 km). Przyczyna: satelita blisko horyzontu dostawał ogromne opóźnienie Saastamoinena, zanim zastosowano maskę. Naprawa: maskowanie w każdej iteracji, dodany test regresji. Progów nie ruszałem.
- Wynik: wszystkie progi F3 spełnione (2880/2880, różnica do RTKLIB 95 % 0,56 m / max 1,12 m, RMS poziomy 0,92 m, pionowy 1,97 m, różnica punktów startowych 0,0014 mm). Patrz `specs/F3.md`.
- Napisane: ADR-0005 (wagi/iteracja), `explain/corrections.md`, `explain/solver.md`.
- Otwarte (zaznaczone, nie blokują): różnica RMS 0,30 m względem RTKLIB niewyjaśniona (kandydaci: składnik wariancji URA, postać Sagnaca, obsługa czasu); maksimum orbity 4,23 m (G14) blisko progu 5 m; przesunięcie radialne −1,38 m = APC vs środek masy nadal hipoteza (możliwa kontrola ANTEX); brak RAIM; bramka F3 autora (przeczytanie `explain/corrections.md` i `solver.md`) otwarta.
- Błąd: pierwsze uruchomienie CLI nie dało wyjścia, bo biblioteki uruchomieniowe MinGW nie były w `PATH` (ciche wyjście z kodem 5); naprawione dodaniem `C:\msys64\ucrt64\bin`.

- F4: scripts/report.py zapisuje 5 wykresów i tabelę liczbową do docs/figures/ (zatwierdzone); README pokazuje wyniki. Zdanie w README o wspólnym powolnym dryfie obu rozwiązań to interpretacja z wykresów (krzywe błędu się pokrywają), nie osobno testowana; ablacja F5 określi ilościowo wkład poszczególnych modeli.
- F5: najpierw specyfikacja z zapisanymi oczekiwaniami, potem `scripts/ablation.py`. Wyniki: 3 z 6 oczekiwań niedoszacowało efektu (Sagnac 21,5 m zamiast „metrów”, no-iono +2,8 m zamiast <1 m, no-mask znacznie gorzej); opisane w `specs/F5.md`. Przebieg no-mask zawodzi w 4 epokach (ta sama przyczyna co w ADR-0005), zaraportowane, celowo bez zabezpieczenia.

- E2: najpierw specyfikacja z progami, wyrocznia RTKLIB GPS+GAL i wartości wzorcowe eph2pos, potem implementacja (wspólny typ efemerydy ze stałymi per system, I/NAV + BGD(E1,E5b), ISB jako piąta niewiadoma tylko przy >= 2 Galileo i >= 5 satelitach). Wszystkie progi spełnione (różnica do RTKLIB 95 % 0,56 m / max 0,96 m, RMS H/U 0,85/1,84 m); GPS-only bez zmian. Do uwagi: brak wyroczni SP3 dla Galileo, BGD E5b (tu) vs E5a (RTKLIB), DOP pomija ISB, E14 niezdrowy w danych z tej doby. Pomocnik testowy najpierw wymagał efemerydy dla każdego obserwowanego satelity i padł na E14; naprawione pomijaniem satelitów bez użytecznego rekordu, tak jak robi solver.
- Błąd: sekcja README straciła znaki odwrotnego apostrofu przy zapisie przez PowerShell (to jego znak ucieczki); naprawione w commicie E2.
- E1 (EGNOS) pominięte: wymaga danych EMS/EDAS za logowaniem; zaznaczone jako zablokowane brakiem danych.

- E3 (batch MPI) nie rozpoczęte: na tym komputerze nie ma środowiska MPI (instalacja MS-MPI to instalacja systemowa, nie robiona bez pytania), a repozytorium zawiera tylko jedną dobę jednej stacji (więcej wymagałoby pobrań i listy stacji). Zaznaczone jako zablokowane, nie pominięte po cichu; kolejność pozostałych rozszerzeń bez zmian.
- E4: najpierw specyfikacja i definicja ukończenia, potem testy, eksport, opcja CLI, szablon. Renderowanie sprawdzone na jednym zrzucie pierwszej klatki; Play i obrót myszą nie były uruchamiane. Pierwsze próby zrzutu nie powiodły się, bo panel przeglądarki miał tylko 384 px szerokości (pasek sterowania się zawijał); pomógł większy emulowany viewport. Viewer jest ortogonalny bez przesłaniania (ADR-0007).

- E5: najpierw specyfikacja z oczekiwaniami, potem testy, kod wsadowy, benchmark. Wynik: AVX2 3,56x (oczekiwanie 2,5x spełnione), baza SSE2 1,27x (oczekiwanie 1,5x niespełnione; zaraportowane jak jest). Pierwsza wersja kodu (6 kroków Newtona) była na bazie wolniejsza od skalaru (0,81x); potem zmniejszyłem pracę nad równaniem Keplera (lepszy punkt startowy, 3 kroki, aktualizacja sin/cos Taylorem), co jest zmianą algorytmiczną, a nie progu; obie wersje są w specs/E5.md. NEON nietestowany (brak sprzętu ARM). Błąd: zabłąkany dosłowny `\n` w komentarzu orbit.hpp po edycji E2, znaleziony przy czytaniu pliku i naprawiony.

- E3 (wsad MPI): najpierw specyfikacja z progami, potem testy jednostkowe i test MPI w ctest (identyczne wyniki bajt w bajt dla 1-3 rang, static/dynamic; izolacja błędów), wspólny `runFile`, `gnss_batch`, `scripts/scaling.py`. Wcześniej zaznaczone jako zablokowane; odblokowane na prośbę autora i po instalacji MS-MPI przez winget. Wynik: sprawność silna 0,88 / 0,75 przy 4 / 8 rangach, słaba 0,70 przy 8 (wszystkie oczekiwania spełnione); udział I/O 45-52 %. Rzeczywiste ustalenia: dwie z dziesięciu planowanych stacji zawiodły (BRUX RINEX 4.01 nieobsługiwany; LAMA uszkodzony rekord zdarzenia), zbiór stacji zmniejszono do 8 zamiast zmieniać parser; pierwszy harmonogram dynamic był 3-5 razy wolniejszy od static, bo MS-MPI nie ma asynchronicznego postępu (hipoteza zgodna z naprawą wątkiem pomocniczym, wnętrza nie badane). Nie zrobiono: przebiegu z zimnym cache, zadań o nierównej wielkości, przebiegu wielowęzłowego. Specyfikacja mówiła o planowanych 20 zadaniach; poprawione na faktycznie użyte 16.
- Odpowiedź autora (2026-11-08): prowadzący nie wymaga konkretnej metody. ADR-0003 zaktualizowany (en, pl); zamyka punkt „do rewizji, jeśli prowadzący wymaga metody”.
- E1 (EGNOS) nadal zablokowane brakiem danych. Kandydackie źródła znalezione wyszukiwaniem (niezweryfikowane, strony mogły się zmienić): EGNOS Message Server (EMS, archiwum FTP komunikatów, podobno bez rejestracji, przez egnos-pro.esa.int/ems) i EDAS (wymaga rejestracji przez stronę wsparcia użytkowników EGNOS). Linki przekazano autorowi.
- Pozostałe otwarte punkty bez zmian: niewyjaśnione 0,30 m RMS względem RTKLIB; orbita G14 max 4,23 m; offset radialny -1,38 m (hipoteza APC vs CoM); brak RAIM; brak wyroczni SP3 dla Galileo; NEON nietestowany; bramka F3 autora (explain/corrections.md, solver.md).

## 2026-11-08 – bramka F3
- Autor potwierdził na czacie („I read it”), że przeczytał `explain/corrections.md` i `explain/solver.md`. Zapisane przez agenta na polecenie autora; **bramka F3 zaliczona.**

- 2026-11-09: viewer pokazuje Ziemię z wielokątami lądów Natural Earth 110m (wypełnione, przycięte do brzegu tarczy) zamiast siatki sferycznej; satelity za tarczą są przyciemnione. Sprawdzone w panelu przeglądarki z trzech punktów widzenia (Europa/Afryka, Ameryki, Antarktyda/brzeg); Play i suwak nie były ponownie testowane po zmianie. Dane: domena publiczna, pobrane raz, zapisane jako `viz/land_110m.json`.

- A1 (Android/Kotlin, prośba prowadzącego): najpierw specyfikacja z progami (specs/A1.md), potem czysty `core` w Kotlinie (port kodu C++), czytnik/zapis RINEX, konwersja pomiarów surowych, dekoder LNAV, cienka aplikacja Android (ADR-0010). Wszystkie progi spełnione (T1 2,3e-5 m, T4 2,4e-5 m, T3/T5 bezstratne, T6/T7 przechodzą); APK się buduje. Zaznaczone, niezweryfikowane: nic nie uruchomiono na telefonie; układ bajtów `GnssNavigationMessage.getData()`, stany pomiarów Galileo i maski parzystości pochodzą z dokumentacji/pamięci i są testowane tylko względem własnego kodera (T7 to test spójności, nie walidacja). Nie zrobione: dekodowanie Galileo I/NAV, L5, faza nośna. Błędy: komentarz KDoc zawierający ciąg gwiazdka-ukośnik zamknął się sam (błąd kompilacji, naprawiony); kilka heredoców w powłoce zawiodło, więc pliki źródłowe zapisano narzędziem do plików. Progi 1 mm mierzone względem CSV z 6 miejscami (dolna granica 2e-5 m).
