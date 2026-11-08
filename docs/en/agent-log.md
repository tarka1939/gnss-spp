# Agent log

## 2026-11-08 – F0 skeleton
- Read handoff, agreed decisions with the author (C++, BOR100POL, extensions E1–E5 in scope after F5, docs split en/pl).
- Installed MSYS2 GCC 16.2, CMake 4.4.4, Ninja via winget/pacman (author approved).
- Mistake: first `python` call hit the Microsoft Store stub on PATH; real Python 3.11 lives in
  `C:\Users\krzys\AppData\Local\Programs\Python\Python311\`. Author pointed it out; I switched to the full path.
- Built skeleton, smoke test green, downloaded and sanity-checked BOR100POL 2026 DOY 288
  (2880 epochs, `C1C` present, `GPSA/GPSB` present).
- Open: author go-ahead to create the private GitHub repo and push (CI proof for F0).
- Author gates (F2, F3) not reached yet.
