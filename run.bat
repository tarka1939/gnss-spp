@echo off
rem One-click launcher: build, test, solve BOR1 DOY 288 (GPS+Galileo), build the 3D viewer and open it.
rem Needs: MSYS2 UCRT64 gcc, CMake, Ninja, Python (see README). Optional: MS-MPI (batch tool).
setlocal
cd /d "%~dp0"
set "PATH=C:\msys64\ucrt64\bin;C:\Program Files\CMake\bin;C:\Program Files\Microsoft MPI\Bin;%PATH%"

echo [1/6] Preparing Python environment...
if not exist .venv\Scripts\python.exe python -m venv .venv
set "PY=.venv\Scripts\python.exe"
%PY% -m pip install -q -r requirements.txt || goto :fail

set "OBS=data\BOR100POL_2026288\BOR100POL_R_20262880000_01D_30S_MO.rnx"
set "NAV=data\BOR100POL_2026288\BRDC00IGS_R_20262880000_01D_MN.rnx"
if not exist "%OBS%" (
  echo [2/6] Downloading BOR1 DOY 288 data...
  %PY% scripts\fetch_data.py || goto :fail
)

echo [3/6] Building...
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release >nul || goto :fail
cmake --build build || goto :fail

echo [4/6] Running tests...
ctest --test-dir build --output-on-failure || goto :fail

echo [5/6] Solving the full day...
if not exist out mkdir out
build\gnss_spp.exe --obs "%OBS%" --nav "%NAV%" --out out\spp.csv --galileo --json out\sats.json --json-stride 10 || goto :fail

echo [6/6] Building and opening the 3D viewer...
%PY% scripts\make_viewer.py out\sats.json out\viewer.html || goto :fail
start "" out\viewer.html

echo.
echo Done. Solutions: out\spp.csv   Viewer: out\viewer.html
pause
exit /b 0

:fail
echo.
echo FAILED - see the messages above.
pause
exit /b 1
