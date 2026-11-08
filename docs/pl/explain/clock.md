# Moduł clock: poprawka zegara satelity

Kod: [src/clock/clock.cpp](../../../src/clock/clock.cpp), nagłówek [clock.hpp](../../../src/clock/clock.hpp).
Źródło: IS-GPS-200, 20.3.3.3.3.1 (wielomian poprawki zegara, człon relatywistyczny) i 20.3.3.3.3.2 (opóźnienie grupowe `TGD`);
rekord nav RINEX 3.0x (pierwsza linia: `af0 af1 af2`, siódma linia: `TGD`).

## Idea
Zegar satelity nie pokazuje dokładnie czasu GPS. Depesza podaje kwadratowy model jego przesunięcia, ważny wokół `toc`.
Odbiornik potrzebuje tego przesunięcia w chwili nadania, bo 1 µs błędu zegara to ok. 300 m błędu pseudoodległości.

## Równania (funkcja `satelliteClockOffsetL1`)
| # | Równanie | Funkcja | Dlaczego |
|---|---|---|---|
| 1 | `Δt = t − toc`, sprowadzone do ±302400 s | `satelliteClockPolynomial` | przejście tygodnia, jak dla `tk` |
| 2 | `poly = af0 + af1·Δt + af2·Δt²` | `satelliteClockPolynomial` | rozgłaszany model odchyłki, dryfu i tempa dryfu |
| 3 | `Δtr = F·e·sqrtA·sin(Ek)`, `F = −4.442807633e-10 s/√m` | `relativisticCorrection` | okresowy efekt relatywistyczny orbity eliptycznej; `Ek` z modułu orbit |
| 4 | `dt_sv(L1) = poly + Δtr − TGD` | `satelliteClockOffsetL1` | użytkownik jednoczęstotliwościowy L1 C/A; konwencja znaku `t_gps = t_sv − dt_sv` |

`F = −2·sqrt(μ)/c²`: potencjał grawitacyjny i prędkość zmieniają się wzdłuż orbity eliptycznej, co moduluje tempo zegara.
Stałe przesunięcie relatywistyczne jest kompensowane na pokładzie przez przestrojenie oscylatora, więc zostaje tylko część okresowa.

## Decyzje i odrzucone alternatywy
- `Δtr` liczę w module clock z `eccentricAnomaly` modułu orbit (jedno źródło `Ek`), a nie z własnym solverem Keplera.
- Wyznaczenie wielomianu w chwili *nadania* `t_tx` to zadanie solvera (F3). Moduł liczy dla podanego czasu.
- Wyrocznia SP3 porównuje **tylko część wielomianową** (ustalone w specyfikacji F2 przed uruchomieniem): zegary IGS są bezjonosferyczne i nie zawierają okresowego członu relatywistycznego ani `TGD`.
- Wspólne przesunięcie skali czasu rozgłoszeniowej względem skali IGS usuwam medianą po satelitach w każdej epoce; to konwencja skali czasu, nie błąd satelity.

## Wyniki (doba BOR100POL, 3072 próbki satelita-epoka względem rapid SP3 IGS)
Reszta samej części wielomianowej po odjęciu mediany: RMS 0,218 m, max 1,229 m (progi 1,5 m i 3 m ustalone wcześniej).
Z `Δtr` RMS wyniósłby 5,08 m, co potwierdza konwencję, że zegary SP3 go nie zawierają.
Przykładowe wielkości: G08 `Δtr = −21,6 ns` (−6,5 m), `TGD = 4,66 ns` (1,4 m).

## Pytania kontrolne
<details><summary>1. Jak duży jest okresowy człon relatywistyczny i dlaczego ∝ e?</summary>

Do ok. 46 ns (ok. 14 m) dla `e = 0,02`: `F·e·sqrtA` ≈ 4,4e-10·0,02·5153. Wynika ze zmian prędkości i potencjału wzdłuż orbity;
dla orbity kołowej oba są stałe i człon znika.
</details>

<details><summary>2. Dlaczego dla L1 C/A odejmujemy `TGD`?</summary>

Rozgłaszany wielomian zegara odnosi się do kombinacji bezjonosferycznej P(L1)/P(L2). Sygnał L1 C/A ma własne opóźnienie
sprzętowe względem niej, które opisuje `TGD`: `dt_L1 = dt_sv − TGD`. Użytkownik dwuczęstotliwościowy (iono-free) go nie odejmuje.
</details>

<details><summary>3. Co jeśli znak `Δtr` będzie błędny?</summary>

Błąd to `2·|Δtr|`, czyli do ok. 28 m zamiast zera, i zmienia się z fazą orbity, więc się nie uśredni.
Tutaj objawiłoby się to pogorszeniem względem zegarów SP3 o kilka metrów (RMS „z Δtr” 5,08 m pokazuje koszt podwójnego zastosowania).
</details>

<details><summary>4. Jak błąd zegara satelity wchodzi do pozycji?</summary>

Jeden do jednego jako błąd pseudoodległości: `c·δt = 0,3 m` na ns. Błąd 1 µs to 300 m dla tego satelity, który LSQ rozkłada na
pozycję i zegar odbiornika zależnie od geometrii.
</details>

<details><summary>5. Po co sprowadzać `Δt` i czym `toc` różni się od `toe`?</summary>

Z tego samego powodu co `tk`: czasy to sekundy tygodnia. `toc` to epoka odniesienia zegara, `toe` epoka odniesienia orbity;
depesza niesie obie i zwykle, ale nie zawsze, są równe (G08 powyżej: obie 345584).
</details>

<details><summary>6. Dlaczego porównujemy z SP3 bez `Δtr` i co znaczy RMS 0,22 m?</summary>

Produkty zegarowe IGS przyjmują konwencję, że okresowy człon relatywistyczny zostawia się użytkownikowi. 0,22 m (0,7 ns) to
jakość zegara rozgłoszeniowego po usunięciu przesunięcia skali czasu, zgodna z typową dokładnością.
</details>
