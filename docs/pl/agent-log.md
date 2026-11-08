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
