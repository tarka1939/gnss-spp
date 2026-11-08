# ADR-0008: Wsadowa propagacja orbit SIMD na rozszerzeniach wektorowych GCC/Clang

Status: zaakceptowane (2026-11-08)

## Kontekst
E5 wymaga przyspieszenia propagacji orbit przez NEON/SIMD. Ta maszyna to x86-64 (AVX2), CI to x86-64, a docelowo autor może używać ARM (NEON). Opcje: (a) intrinsics per ISA, (b) biblioteka SIMD (xsimd, std::experimental::simd, Highway), (c) rozszerzenia wektorowe kompilatora, (d) poleganie na auto-wektoryzacji kodu skalarnego.

## Decyzja
(c): `v4d = double __attribute__((vector_size(32)))` w `src/orbit/orbit_simd.cpp`, jedno źródło dla AVX2, SSE2 i NEON.
- (a) wymaga dwóch ścieżek, a ścieżki NEON nie dało się tu uruchomić ani przetestować. Odrzucone.
- (b) dodaje zależność (a `std::experimental::simd` nie ma w MSVC/libc++); kod jest na tyle mały, że jej nie potrzebuje. Odrzucone.
- (d) nie działa: kod skalarny woła `sin`/`cos`/`atan2` z libm, których kompilator nie zwektoryzuje bez wektorowej biblioteki matematycznej (`libmvec` jest tylko w glibc).
Kod wsadowy ma więc własny `sincos` (redukcja + Taylor) i omija `atan2`; dokładność jest testowana względem wzorca skalarnego na progu 1e-6 m (nie twierdzę, że faktyczny błąd jest znacznie mniejszy, testowany jest tylko próg).
AVX2 to opcjonalna opcja CMake dla tego jednego pliku (`-DGNSS_AVX2=ON`), bez dyspozycji CPU w czasie działania; domyślny build pozostaje przenośny (baza SSE2, gdzie wsad jest tylko 1,27x szybszy od skalaru). Build z dyspozycją w czasie działania byłby następnym krokiem, gdyby AVX2 miało być domyślne.

## Konsekwencje
- Skalarne `satellitePositionEcef` pozostaje wzorcem i rozwiązaniem zapasowym (satelity z e >= 0,1).
- Stała liczba iteracji Keplera jest poprawna dla e < 0,1 (GPS/Galileo e < 0,03); opisane w nagłówku, przetestowane przypadkiem zapasowym.
- NEON nietestowany; ARM64 użyje tego samego kodu przez rozszerzenia wektorowe (kontrakcja FMA zmienia tam zaokrąglenia na poziomie 1e-16, pokryte tolerancją). Zaznaczone.
- Wyniki i uczciwe niespełnienie oczekiwania dla bazy: docs/pl/specs/E5.md.
