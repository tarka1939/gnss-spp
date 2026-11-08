# ADR-0002: Stacja i dzień referencyjny

Status: przyjęta (2026-11-08)

## Decyzja
Główny zbiór danych: stacja **BOR1** (Borowiec), identyfikator RINEX 3 `BOR100POL`, **2026-10-15 (rok 2026, DOY 288)**,
interwał 30 s (2880 epok).

Źródło: archiwum IGS w BKG, `https://igs.bkg.bund.de/root_ftp/IGS/obs/2026/288/`
(`BOR100POL_R_20262880000_01D_30S_MO.crx.gz` oraz `..._GN.rnx.gz`, plik nawigacyjny tylko GPS, ze stacji).

Zweryfikowane po pobraniu: plik obserwacyjny RINEX 3.02 mieszany, obserwacje GPS zawierają `C1C`; plik nawigacyjny
zawiera parametry jonosfery `GPSA`/`GPSB`. Sumy SHA-256 zapisuje `scripts/fetch_data.py` obok danych.

## Uwagi
- Współrzędne referencyjne muszą pochodzić z rozwiązania IGS/EPN (SINEX), a nie z `APPROX POSITION XYZ` w RINEX.
- Stacje zapasowe: `LAMA00POL`, `WROC00POL`, `JOZE00POL`.
- Każda tabela wyników i wykres podaje stację i datę.
