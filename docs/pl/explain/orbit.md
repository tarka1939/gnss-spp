# Moduł orbit: pozycja satelity z efemerydy rozgłoszeniowej

Kod: [src/orbit/orbit.cpp](../../../src/orbit/orbit.cpp), nagłówek [orbit.hpp](../../../src/orbit/orbit.hpp).
Źródło: IS-GPS-200, tabela 20-IV („Elements of coordinate systems”); parametry w tabeli 20-III; format rekordu nav w RINEX 3.0x.
Status: **spike** (jeden satelita, 8 epok). Sprawdzenie wszystkich satelitów przez całą dobę to F2.

## Idea
Efemeryda opisuje orbitę keplerowską w epoce odniesienia `toe` plus poprawki harmoniczne i tempa zmian. Propagujemy
do czasu `t`, liczymy pozycję w płaszczyźnie orbity i obracamy do układu związanego z Ziemią (ECEF), uwzględniając
obrót Ziemi pod orbitą.

## Wyprowadzenie krok po kroku (funkcja `satellitePositionEcef`)
| # | Równanie | Znaczenie | Dlaczego |
|---|---|---|---|
| 1 | `A = (sqrtA)^2` | półoś wielka | w depeszy jest sqrt(A) |
| 2 | `n0 = sqrt(mu / A^3)` | ruch średni z Keplera | III prawo Keplera |
| 3 | `tk = t - toe`, sprowadzone do ±302400 s | czas od epoki odniesienia | `wrapWeek`; obsługa przejścia tygodnia |
| 4 | `n = n0 + Δn` | poprawiony ruch średni | Δn koryguje błędy modelu grawitacji |
| 5 | `Mk = M0 + n·tk` | anomalia średnia | kąt rosnący jednostajnie |
| 6 | `Mk = Ek - e·sin(Ek)` | równanie Keplera | przestępne; iteracja Newtona do `|ΔE| < 1e-12` (`solveKepler`) |
| 7 | `vk = atan2(sqrt(1-e²)·sinEk, cosEk - e)` | anomalia prawdziwa | kąt widziany ze środka Ziemi |
| 8 | `Φk = vk + ω` | argument szerokości | kąt od węzła wstępującego |
| 9 | `δuk, δrk, δik` = `{Cus,Crs,Cis}·sin2Φk + {Cuc,Crc,Cic}·cos2Φk` | poprawki drugiej harmonicznej | spłaszczenie Ziemi, Słońce, Księżyc |
| 10 | `uk = Φk + δuk`, `rk = A(1 - e·cosEk) + δrk`, `ik = i0 + δik + IDOT·tk` | wartości poprawione | |
| 11 | `x' = rk·cos uk`, `y' = rk·sin uk` | pozycja w płaszczyźnie orbity | |
| 12 | `Ωk = Ω0 + (Ω̇ - Ω̇e)·tk - Ω̇e·toe` | długość węzła w ECEF | `Ω0` odnosi się do początku tygodnia, więc odejmujemy `Ω̇e·toe`; `-Ω̇e·tk`, bo ECEF się obraca |
| 13 | `x = x'cosΩk - y'cos(ik)sinΩk`, `y = x'sinΩk + y'cos(ik)cosΩk`, `z = y'sin(ik)` | pozycja ECEF | obrót o `ik` wokół x, potem o `Ωk` wokół z |

Stałe (IS-GPS-200, nie mieszać z Galileo): `mu = 3.986005e14 m³/s²`, `Ω̇e = 7.2921151467e-5 rad/s`.

## Decyzje i odrzucone alternatywy
- **Iteracja Newtona ze sprawdzeniem zbieżności** zamiast stałej liczby iteracji (wymóg handoffu). Start `Ek = Mk` wystarcza, bo `e < 0.03`.
- **Bez `sincos` i SIMD** w MVP: najpierw czytelność i możliwość obrony (E5 zwektoryzuje później, ta wersja zostaje wzorcem skalarnym).
- **Brak sprawdzania `|tk|`** w funkcji; wybór efemerydy (najbliższe `toe`, zdrowa, < ok. 2 h) należy do wywołującego.
- **Wyrocznia: szybkie orbity IGS (rapid SP3)**, bo produkt finalny nie był jeszcze opublikowany dla tej daty. SP3 podaje środek masy, a efemeryda centrum fazowe anteny, więc systematyczna różnica rzędu 1 m jest oczekiwana i nie jest błędem.

## Wynik spike'a (G08, 2026-10-15, toe=345584, 8 epok co 15 min)
Różnica 3D względem SP3: 1,44; 1,47; 1,51; 1,56; 1,64; 1,71; 1,68; 1,49 m. Tolerancja 5 m została ustalona przed porównaniem
(patrz nagłówek testu). Gładka, wolnozmienna różnica pasuje do systematycznego przesunięcia APC/środek masy plus zwykły
błąd orbity rozgłoszeniowej; to na razie oczekiwanie, nie dowód. W F2 trzeba rozłożyć błąd na składowe radialną, wzdłuż
orbity i poprzeczną, żeby to sprawdzić.

## Pytania kontrolne
<details><summary>1. Po co sprowadzać `tk` do ±302400 s?</summary>

`toe` i `t` to sekundy tygodnia GPS. Przy przejściu tygodnia `t - toe` może być o ±604800 s inne niż prawdziwa różnica
czasu; sprowadzenie daje faktyczną różnicę (co najwyżej kilka godzin).
</details>

<details><summary>2. Dlaczego odejmujemy `Ω̇e·toe` w `Ωk`?</summary>

`Ω0` to długość węzła na początku tygodnia, nie w `toe`. Węzeł w ECEF porusza się z prędkością `(Ω̇ - Ω̇e)`, więc
żeby odnieść go do `toe`, uwzględniamy `Ω̇e·toe` obrotu Ziemi. IS-GPS-200 zapisuje to dokładnie tak.
</details>

<details><summary>3. Co się stanie, jeśli pominiemy `Δn`?</summary>

Błąd anomalii średniej `Δn·tk`. Dla `Δn ≈ 5e-9 rad/s` i `tk = 3600 s` to `1,8e-5 rad`, razy `A ≈ 2,66e7 m` daje ok. 480 m wzdłuż orbity.
</details>

<details><summary>4. Po co poprawki drugiej harmonicznej, skoro orbita jest prawie keplerowska?</summary>

Perturbacje (spłaszczenie Ziemi J2, Słońce, Księżyc) nie są keplerowskie. Poprawki to dziesiątki do setek metrów
(`Crc = 239 m` dla G08), więc ich pominięcie niszczy dokładność rzędu metra.
</details>

<details><summary>5. Dlaczego 1,5 m różnicy względem SP3 może być poprawne?</summary>

Efemeryda rozgłoszeniowa to predykcja (błąd orbity ok. 1 m), SP3 to rozwiązanie z postprocessingu; SP3 odnosi się do
środka masy, a efemeryda do centrum fazowego anteny.
</details>

<details><summary>6. Czy ta pozycja nadaje się wprost do pseudoodległości?</summary>

Niezupełnie. To pozycja w ECEF z chwili `t`. Sygnał leciał ok. 70 ms, w czasie których Ziemia się obróciła, więc solver
obraca ją o `Ω̇e·τ` (Sagnac) i liczy w chwili nadania (F3).
</details>
