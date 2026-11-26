# ADR-0010: Aplikacja Android jako czysty rdzeń Kotlin plus cienki moduł Android

Status: przyjęta (2026-11-26)

## Kontekst
Prowadzący prosi o aplikację Kotlin (Android), która odbiera pomiary GNSS i wiadomości nawigacyjne, loguje je, liczy pozycje satelitów, konwertuje sygnał do RINEX i opcjonalnie liczy pozycję. Projekt C++ ma już orbity, zegar, poprawki, solver i parser RINEX.

## Opcje
| Opcja | Zalety | Wady |
|---|---|---|
| Użyć kodu C++ przez JNI/NDK | Jedna implementacja | NDK + CMake + Eigen na Androidzie; numerykę da się testować tylko na urządzeniu/emulatorze; aplikacja przestaje być „aplikacją Kotlin” na potrzeby zajęć |
| Przeportować algorytmy do Kotlina, C++ zostaje wzorcem | Numeryka działa jako zwykłe testy JVM na PC; dane testowe i wynik C++ są wyrocznią; czytelne na zajęcia | Dwie implementacje do utrzymania |
| Wszystko w module Android | Mniej modułów | Brak testów bez urządzenia; klasy Android SDK wchodzą do numeryki |

## Decyzja
Port. `android/core` to zwykły moduł Kotlin/JVM bez klas Androida (czas, orbita, zegar, Klobuchar, Saastamoinen, Sagnac, ważone MNK z ISB, czytnik/zapis RINEX, konwersja pomiarów surowych, dekoder LNAV). `android/app` to cienkie Activity plus klasa rejestratora tłumacząca obiekty Androida na typy rdzenia. C++ zostaje wzorcem: SPP w Kotlinie jest testowane względem jego wyniku (T1), a pliki RINEX zapisane w Kotlinie rozwiązuje binarka C++ (T4).

## Konsekwencje
- Cała numeryka jest testowana bez telefonu (16 testów, progi w specs/A1.md). Czego nie da się tu przetestować: nasłuchów Androida, obsługi stanów `GnssMeasurement` dla Galileo, układu bajtów `GnssNavigationMessage.getData()` i prawdziwych ramek LNAV. Błąd parzystości na prawdziwych danych będzie widoczny w aplikacji jako „parity failures”, a nie jako po cichu błędne efemerydy.
- Dwie bazy kodu trzeba utrzymywać zgodnie; testy T1/T4 wychwytują rozbieżność na wycinku BOR1.
- Toolchain Gradle: AGP 9.1.0 (wbudowany Kotlin), wtyczka Kotlin JVM 2.2.10 dla `core`, Gradle 9.3.1, cel JVM 17.
