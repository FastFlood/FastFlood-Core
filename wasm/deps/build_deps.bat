@echo off
rem The libraries for WebAssembly (GDAL, PROJ, GEOS, curl, OpenSSL, SQLite, zlib) built on this computer, for the
rem version of Emscripten the build uses here: in WSL (Linux in Windows), with build_deps.sh and package_deps.sh, into
rem external\wasm-deps (Emscripten 3) or external\wasm-deps-em^<major^>, which cmake\Emscripten.cmake then takes. About
rem an hour the first time. Needs WSL (once, as administrator: wsl --install -d Ubuntu, then restart).
rem   wasm\deps\build_deps.bat [version of Emscripten]     (default: that of the emsdk in EMSDK)
setlocal
for %%r in ("%~dp0..\..") do set "ROOT=%%~fr"

rem the version: as given, else that of the emsdk activated here
set "EMV=%~1"
if not defined EMV if defined EMSDK if exist "%EMSDK%\upstream\emscripten\emscripten-version.txt" set /p EMV=<"%EMSDK%\upstream\emscripten\emscripten-version.txt"
if defined EMV set "EMV=%EMV:"=%"
if not defined EMV (echo Which version of Emscripten? wasm\deps\build_deps.bat 7.0.5& goto :fail)

where wsl >nul 2>nul || (echo No WSL: as administrator run "wsl --install -d Ubuntu", restart, and run this again& goto :fail)
wsl -e true >nul 2>nul || (echo WSL has no Linux yet: as administrator run "wsl --install -d Ubuntu", restart, and run this again& goto :fail)

rem the repository as Linux sees it
set "WROOT="
for /f "delims=" %%p in ('wsl -e wslpath -a "%ROOT:\=/%"') do set "WROOT=%%p"
if not defined WROOT (echo WSL can not see %ROOT%& goto :fail)

echo Libraries for WebAssembly with Emscripten %EMV%, in WSL
wsl -e bash "%WROOT%/wasm/deps/build_deps_wsl.sh" "%EMV%" || goto :fail
echo.
echo Done. Delete build-wasm once, then build as before (wasm\run.bat, android\run.bat).
pause
exit /b 0

:fail
pause
exit /b 1
