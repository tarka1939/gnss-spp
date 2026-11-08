# Solver: czas nadania, najmniejsze kwadraty, DOP

Kod: [src/solver/solver.cpp](../../../src/solver/solver.cpp), nagłówek [solver.hpp](../../../src/solver/solver.hpp). Decyzje: [ADR-0003](../adr/0003-solution-method.md), [ADR-0005](../adr/0005-waga-obserwacji-i-strategia-iteracji.md).

## Idea
Cztery niewiadome `(x, y, z, c·dt_r)` i co najmniej cztery pseudoodległości. Model `P_i + c·dt_sv,i − I_i − T_i = ρ_i(x) + c·dt_r` jest nieliniowy względem pozycji, więc jest linearyzowany
wokół bieżącego oszacowania i rozwiązywany wielokrotnie (Gauss–Newton), aż poprawka spadnie poniżej 0,1 mm.

## Równania
| # | Równanie | Gdzie | Po co |
|---|---|---|---|
| 1 | `t_sv = t_tag − P/c` | `satelliteState` | czas nadania w zegarze satelity; błąd zegara odbiornika jest w `P`, więc w `t_tag − P/c` się redukuje |
| 2 | `t_tx = t_sv − dt_sv`, `dt_sv` liczone dwukrotnie | `satelliteState` | czas GPS nadania, w którym liczona jest orbita |
| 3 | `r_s = R_z(−Ω̇e τ) · r_s(t_tx)`, `τ = ‖r_s − r‖/c` | `sagnacRotate` | ECEF w chwili odbioru |
| 4 | `ρ = ‖r_s − r‖`, `e = (r_s − r)/ρ` | `solveEpoch` | geometria |
| 5 | `v = P + c·dt_sv − I − T − ρ − c·dt_r` | `solveEpoch` | reszta przed dopasowaniem (zmierzone minus obliczone) |
| 6 | `G = [−eᵀ  1]` | `solveEpoch` | macierz układu, jeden wiersz na satelitę |
| 7 | `δx = (GᵀWG)⁻¹ GᵀW v`, `W = diag(1/σ²)` | `solveEpoch` | ważone równania normalne; `(x, c dt_r) += δx` |
| 8 | `Q = (GᵀG)⁻¹` w ENU: GDOP = √tr Q, PDOP = √(Q₁₁+Q₂₂+Q₃₃), HDOP = √(Q₁₁+Q₂₂), VDOP = √Q₃₃ | `computeDops` | siła geometrii; bez wag |

`W` używa wariancji zgodnej z RTKLIB (ADR-0005). Punkt linearyzacji steruje też `I`, `T` i elewacją, więc są przeliczane w każdej iteracji.

## Decyzje i odrzucone alternatywy
- **Zegar odbiornika w znacznikach czasu:** przesunięcie zegara odbiornika (do ms) nie jest estymowane przed obliczeniem pozycji satelity. Ponieważ `P` zawiera `c·dt_r`, `t_tag − P/c` jest dokładnie czasem nadania w zegarze satelity,
  więc błąd pozycji z nieskorygowanego przesunięcia 1 ms (≈ 4 m) nie występuje. Zweryfikowane symulacją z przesunięciem 1 ms (`tests/unit/test_solver.cpp`).
- **Punkt startowy:** dowolny. Od (0,0,0) potrzeba najwyżej 6 iteracji dla doby BOR1, od pozycji z nagłówka 3; wyniki zgadzają się do 0,0014 mm.
- **Maska wewnątrz iteracji** (ADR-0005), po tym jak pierwszy iterat przeniósł pozycję blisko Ziemi.
- **Brak RAIM / testu chi-kwadrat** (RTKLIB go ma): niepotrzebny dla tego zbioru (żadna epoka nie zawiodła), oznaczony jako możliwe rozszerzenie.
- DOP bez wag i liczony w lokalnym ENU, więc HDOP/VDOP są poziomy/pionowy.

## Wyniki (BOR100POL 2026-10-15, 2880 epok, 7–12 satelitów, średnio 9,2)
| Sprawdzenie | Próg (ustalony wcześniej) | Wynik |
|---|---|---|
| Epoki z rozwiązaniem | 2880 | 2880 (0 pominiętych) |
| Różnica do RTKLIB, 3D, na epokę | 95 % < 1,5 m, max < 5 m | 95 % 0,56 m, max 1,12 m, RMS 0,30 m |
| RMS poziomy względem referencji IGS | ≤ 1,9 m | 0,92 m (RTKLIB 0,95 m) |
| RMS pionowy względem referencji IGS | ≤ 4,0 m | 1,97 m (RTKLIB 2,00 m) |
| Start (0,0,0) vs nagłówek | < 1 mm | 0,0014 mm |
| Iteracje w przebiegu | ≤ 10 | 6 (start od zera), 3 (start z nagłówka) |
DOP: GDOP 1,3–4,3 (średnio 2,0), PDOP średnio 1,8, HDOP średnio 0,98, VDOP średnio 1,5.
Średni błąd E/N/U = +0,26/+0,15/−1,44 m: systematyczne przesunięcie pionowe, które pokazuje też RTKLIB (−1,52 m), więc nie jest specyficzne dla tej implementacji. Przyczyna jeszcze niezbadana (rozbije ją ablacja F5).

## Pytania kontrolne
<details><summary>1. Dlaczego przy liczeniu pozycji satelity można pominąć błąd zegara odbiornika i co by to kosztowało inaczej?</summary>

Jest w `P`, więc `t_tag − P/c` równa się czasowi nadania w zegarze satelity i błąd zegara się redukuje. Gdyby użyć `t_tag` jako czasu GPS odbioru przy przesunięciu 1 ms, pozycja satelity
byłaby wzięta w złej chwili: satelita porusza się z ~3,9 km/s, czyli ~4 m wzdłuż orbity, co daje błąd pozycji rzędu metrów.
</details>

<details><summary>2. Dlaczego wiersz `G` to `[−e 1]` ze znakiem minus?</summary>

`ρ = ‖r_s − r‖`, więc `∂ρ/∂r = −(r_s − r)/ρ = −e`. Kolumna zegara to `+1`, bo `c·dt_r` wchodzi do `P` z plusem.
</details>

<details><summary>3. Co oznacza fizycznie, że solver jest zbieżny od (0,0,0)?</summary>

Problem jest tylko łagodnie nieliniowy: satelity są 20 000 km daleko, więc wektory widzenia zmieniają się niewiele przy zmianach pozycji rzędu promienia Ziemi, a Gauss–Newton zbiega szybko nawet ze startu odległego o 6 370 km (zmierzone: najwyżej 6 iteracji w całej dobie).
</details>

<details><summary>4. Czego nauczyły cztery epoki bez zbieżności?</summary>

Nieciągłość w modelu (troposfera na horyzoncie) psuje Gaussa–Newtona: jakobian ignoruje zależność opóźnienia od pozycji, więc poprawka oscyluje. Naprawa: satelity poniżej maski nie wchodzą do żadnej iteracji (ADR-0005).
</details>

<details><summary>5. Dlaczego błąd pionowy jest większy niż poziomy?</summary>

Wszystkie satelity są nad horyzontem, więc geometria nie ma ograniczenia „od dołu”: VDOP (1,5) jest większy niż HDOP (1,0). Dodatkowo pozycja pionowa koreluje z zegarem odbiornika i błędem troposfery, które działają na każdą odległość z prawie tym samym znakiem.
</details>

<details><summary>6. Co mówi DOP, a czego nie mówi?</summary>

Skaluje błąd odległości do błędu pozycji dla danej geometrii (`σ_poz ≈ DOP · σ_odl`). Nic nie mówi o rzeczywistym błędzie odległości (bias jonosfery, wielodrogowość), a przy wagach prawdziwa kowariancja to `(GᵀWG)⁻¹`, nie `(GᵀG)⁻¹`.
</details>

<details><summary>7. Jak porównanie z RTKLIB może być sensowne, skoro oba używają modeli rozgłoszeniowych?</summary>

Testuje implementację, nie modele: przy tych samych modelach i wagach oba programy powinny się zgadzać znacznie poniżej błędu modeli. Pozostała różnica RMS 0,30 m nie jest jeszcze wyjaśniona; kandydaci to składnik wariancji efemerydy RTKLIB (nie przejęty, ADR-0005), jego pierwszorzędowy człon Sagnaca i inna obsługa czasu. Błąd względem referencji IGS (1–2 m) wynika głównie z modeli i jest niemal taki sam dla obu programów.
</details>
