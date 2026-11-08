# ADR-0001: C++20 + CMake + Eigen + Catch2

Status: przyjęta (2026-11-08)

## Kontekst
Projekt wymaga implementacji numerycznej SPP. Planowane rozszerzenia to przetwarzanie MPI i wektoryzacja
NEON/SIMD. Autor zna C/C++, Pythona i Javę. Na komputerze nie było toolchaina C++, a Java to tylko wersja 8.

## Decyzja
- C++20, CMake (>= 3.24) i Ninja; lokalnie GCC 16 (MSYS2 UCRT64), w CI GCC na Ubuntu.
- Eigen 3.4 do algebry liniowej, Catch2 v3 do testów, oba przez `FetchContent` (przypięte wersje).
- Python 3 tylko do narzędzi (pobieranie danych, raport, wykresy).

## Odrzucone alternatywy
- Java 21 + Gradle + EJML: solver byłby w porządku, ale rozszerzenia MPI/SIMD są niewygodne, a trzeba by aktualizować JDK.
- Sam Python: szybki, ale słabszy sygnał w portfolio juniora C++ i brak drogi do SIMD/MPI.

## Konsekwencje
Budowanie lokalne i w CI musi pozostać przenośne między kompilatorami (włączone ostrzeżenia `-Wall -Wextra -Wpedantic -Wconversion`).
