@echo off
rem FastHazard in the browser on this computer (Windows: double click, or run it in a terminal): builds it when
rem needed, serves it and opens it.   wasm\run.bat [toolbox ^| app]   (see run.py)
cd /d "%~dp0"
where py >nul 2>nul
if %errorlevel%==0 (py -3 run.py %*) else (python run.py %*)
if errorlevel 1 pause
