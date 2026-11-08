# Poprawki i geometria: Klobuchar, Saastamoinen, Sagnac, ECEF/ENU

Kod: [src/corrections/corrections.cpp](../../../src/corrections/corrections.cpp), [src/geo/geo.cpp](../../../src/geo/geo.cpp).
Źródła: IS-GPS-200 20.3.3.5.2.5 (Klobuchar), Saastamoinen (1972) w postaci z RTKLIB `tropmodel`, WGS84.
Wszystkie wartości liczbowe sprawdzono względem funkcji RTKLIB (`ionmodel`, `tropmodel`, `ecef2pos`, `satazel`, `dops`), patrz `tests/unit/test_geo_corrections.cpp`.

## Idea
Każda pseudoodległość `P = ρ + c·dt_r − c·dt_sv + I + T + ε`. Zegar satelity, jonosferę `I` i troposferę `T` trzeba usunąć lub modelować; `ρ` to odległość geometryczna,
którą trzeba liczyć w układzie uwzględniającym obrót Ziemi w czasie propagacji sygnału.

## Równania
### Klobuchar (jonosfera L1), funkcja `klobucharDelay`
| # | Równanie | Znaczenie |
|---|---|---|
| 1 | `ψ = 0,0137/(E + 0,11) − 0,022` | kąt środkowy między użytkownikiem a punktem przebicia cienkiej powłoki na wysokości 350 km, `E` w półkolach |
| 2 | `φ_I = φ_u + ψ cos A` (obcięte do ±0,416), `λ_I = λ_u + ψ sin A / cos φ_I` | punkt przebicia |
| 3 | `φ_m = φ_I + 0,064 cos(λ_I − 1,617)` | szerokość geomagnetyczna |
| 4 | `t = 43200 λ_I + t_gps` mod 86400 | czas lokalny w punkcie przebicia |
| 5 | `F = 1 + 16 (0,53 − E)³` | współczynnik skosu |
| 6 | `AMP = Σ α_n φ_m^n` (≥ 0), `PER = Σ β_n φ_m^n` (≥ 72000) | amplituda i okres półcosinusoidy |
| 7 | `x = 2π(t − 50400)/PER`; `δ = F·(5e-9 + AMP(1 − x²/2 + x⁴/24))` dla `|x| < 1,57`, inaczej `F·5e-9` | opóźnienie w sekundach; mnożone przez `c` |

Model usuwa ok. 50 % opóźnienia jonosferycznego (RMS). Wartość nocna to stałe 5 ns (1,5 m) razy `F`.

### Saastamoinen (troposfera), funkcja `saastamoinenDelay`
Atmosfera standardowa: `p = 1013,25 (1 − 2,2557e-5 h)^5,2568` hPa, `T = 15 − 6,5e-3 h + 273,16` K, prężność pary `e = 6,108 · RH · exp((17,15 T − 4684)/(T − 38,45))` hPa, `RH = 0,7`.
`T_skośne = [0,0022768 p / (1 − 0,00266 cos 2φ − 0,00028 h/1000) + 0,002277 (1255/T + 0,05) e] / sin(el)`.
Część hydrostatyczna ≈ 2,3 m w zenicie, mokra ≈ 0,1 m (atmosfera standardowa, nie zmierzona pogoda).
Odwzorowanie `1/sin(el)` jest zgrubne poniżej ok. 10° (powód maski 10°) i rozbiega się na horyzoncie.

### Sagnac, funkcja `sagnacRotate`
Układ ECEF obraca się z prędkością Ω̇e = 7,2921151467e-5 rad/s. W czasie propagacji `τ ≈ 0,07 s` Ziemia obraca się o `θ = Ω̇e τ ≈ 5e-6 rad`, więc satelitę, stałego w ECEF z chwili nadania,
trzeba obrócić do ECEF z chwili odbioru: `x' = x cos θ + y sin θ`, `y' = −x sin θ + y cos θ`. Wpływ do ok. 30 m na odległość.
`τ` to odległość geometryczna podzielona przez `c`, przeliczana w każdej iteracji.

### Układy geodezyjny i lokalny (`geo`)
- ECEF → geodezyjne: iteracja `φ = atan2(z + e² N sin φ, p)` z `N = a/√(1 − e² sin²φ)`, `h = p/cos φ − N` (lub `z/sin φ − N(1 − e²)` blisko biegunów).
- Macierz obrotu ENU z `(φ, λ)`; azymut `A = atan2(E, N)`, elewacja `el = atan2(U, √(E² + N²))`.

## Decyzje i odrzucone alternatywy
- Parametry Klobuchara pochodzą z nagłówka pliku nav (`GPSA`, `GPSB`); jako `t` użyty jest czas GPS tygodnia w chwili odbioru.
- Saastamoinen ze stałą atmosferą standardową i RH 0,7 (jak w RTKLIB) zamiast zmierzonej pogody; projekt nie ma danych meteorologicznych dla BOR1.
- Odrzucone: funkcje mapujące Niell/GMF (dokładniejsze; maska 10° czyni proste odwzorowanie akceptowalnym, może być rozszerzeniem).
- Sagnac jako obrót pozycji satelity (nie pierwszorzędowy człon odległości z RTKLIB `Ω̇e (x_s y_r − y_s x_r)/c`); oba zgadzają się do ~mm.

## Wyniki
Odtwarza RTKLIB do 1e-9 m (Klobuchar, Saastamoinen) i 1e-11 rad (kąty geodezyjne) na wektorach testowych. Wielkości z wektorów testowych: Klobuchar 1,5 m (noc, zenit) do 6,8 m (popołudnie, elewacja 11,5°, przykładowe współczynniki);
Saastamoinen 2,39 m przy elewacji 86°, 12,0 m przy 11,5° dla BOR1 (h = 124 m).

## Pytania kontrolne
<details><summary>1. Dlaczego opóźnienie Klobuchara nigdy nie spada poniżej 5 ns·F, nawet w nocy, i czym jest granica 1,57?</summary>

ICD modeluje krzywą dobową jako półcosinusoidę tylko dla `|x| < π/2` (1,57 to wartość obcięta); poza nią krzywa jest zastąpiona stałą wartością nocną 5 ns.
Cosinus jest aproksymowany rozwinięciem Taylora do x⁴, bo argument jest w oknie mały.
</details>

<details><summary>2. Dlaczego jonosfery nie można poprawić w odbiorniku jednoczęstotliwościowym przez zwykłe odjęcie i co naprawia Klobuchar?</summary>

Opóźnienie zależy od zawartości elektronów (zmienia się z dniem, miejscem, aktywnością Słońca) i jest ∝ 1/f². Odbiorniki dwuczęstotliwościowe je mierzą. Odbiornik jednoczęstotliwościowy
może użyć tylko zgrubnego modelu sterowanego 8 współczynnikami nadawanymi raz na dobę, który usuwa około połowy błędu.
</details>

<details><summary>3. Jaki znak ma poprawka Sagnaca i co się stanie, gdy kierunek obrotu będzie zły?</summary>

Satelita jest obracany o −Ω̇e τ wokół z (Ziemia obraca się na wschód → w układzie chwili odbioru satelita jest przesunięty na zachód). Zły znak podwaja błąd zamiast go usuwać:
dziesiątki metrów w odległości, kilka metrów błędu pozycji (ablacja F5 i `tests/unit/test_solver.cpp` pokazują 1..60 m po pominięciu Sagnaca).
</details>

<details><summary>4. Dlaczego opóźnienia atmosferyczne rosną ze spadkiem elewacji i dlaczego model jest ograniczony maską elewacji?</summary>

Promień przechodzi przez atmosferę ukośnie; długość drogi skaluje się mniej więcej jak `1/sin(el)` dla troposfery i jak czynnik `F` dla jonosfery. Proste funkcje mapujące są niedokładne blisko
horyzontu, a wielodrogowość jest silniejsza, więc maska 10° wymienia geometrię na wielkość błędu.
</details>

<details><summary>5. Czym różni się szerokość geodezyjna od geocentrycznej i dlaczego ENU wymaga geodezyjnej?</summary>

Normalna do elipsoidy (lokalne „w górę”) nie przechodzi przez środek Ziemi poza biegunami i równikiem; szerokość geodezyjna to kąt normalnej, który wyznacza lokalną pionową dla ENU i dla wysokości.
</details>

<details><summary>6. Jak zwalidowano funkcję Saastamoinena bez prawdziwych danych pogodowych?</summary>

Względem `tropmodel` z RTKLIB na tych samych danych wejściowych oraz kontrolami fizycznymi (zenit ≈ 2,3 m, skalowanie `1/sin(el)`, spadek z wysokością). To dowodzi poprawności implementacji, nie dokładności modelu.
</details>
