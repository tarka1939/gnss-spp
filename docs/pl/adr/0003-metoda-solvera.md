# ADR-0003: Metoda wyznaczania pozycji

Status: przyjęta (2026-11-08). Autor potwierdził (2026-11-08), że prowadzący nie wymaga konkretnej metody, więc nie ma czego rewidować.

## Kontekst
Prowadzący nie narzuca języka ani metody (potwierdzone przez autora 2026-11-08). Opcje obliczania pozycji z pseudoodległości:

| Opcja | Zalety | Wady |
|---|---|---|
| Iteracyjna metoda najmniejszych kwadratów (Gauss-Newton) na zlinearyzowanych równaniach | Standard w odbiornikach i RTKLIB; łatwe ważenie; DOP wynika z `(GᵀG)⁻¹`; naturalne rozszerzenie o dodatkowe niewiadome (ISB) | Potrzebuje przybliżenia początkowego (zbiega ze środka Ziemi w kilku iteracjach) |
| Rozwiązanie zamknięte (Bancroft) | Bez przybliżenia początkowego | Brak naturalnego ważenia i DOP; trudne rozszerzenie na wiele systemów; najlepsze jako punkt startowy |
| Filtr Kalmana (EKF) | Wykorzystuje dynamikę, wygładza | Wymaga modelu ruchu; trudniej wyjaśnić walidację statyczną; przerost formy dla MVP |

## Decyzja
Iteracyjna metoda najmniejszych kwadratów z 4 niewiadomymi (x, y, z, c·dt_r); wektor stanu ma rozmiar zależny od liczby
systemów GNSS, aby Galileo (ISB) dało się dodać później. Kryterium zbieżności `|Δx| < 1e-4 m`, maksymalnie 10 iteracji.
Start z (0,0,0); test sprawdza, że start z `APPROX POSITION XYZ` daje ten sam wynik.

## Konsekwencje
Solver jest wydzielony w `src/solver/`, więc inną metodę można dodać bez zmian w parserze, orbitach i poprawkach.
