@echo off
rem FastHazard in the browser on this computer (Windows: double click, or run it in a terminal): builds what changed
rem (Emscripten, from where it is installed: tools\wasm\activate_emsdk.bat), serves it and opens it.
rem   wasm\run.bat [toolbox ^| app] [--no-build ^| --build-only] [--port 8000]   (see run.py)
setlocal
cd /d "%~dp0"
call "%~dp0..\tools\wasm\activate_emsdk.bat"
where py >nul 2>nul
if %errorlevel%==0 (py -3 run.py %*) else (python run.py %*)
if errorlevel 1 pause
