@echo off
rem Emscripten for this console, when it is not active yet (wasm\run.bat and android\run.bat call this): emsdk_env.bat
rem of the emsdk in EMSDK, in %USERPROFILE%\emsdk, in C:\emsdk, or next to FastFlood-Core (..\emsdk).
where emcmake >nul 2>nul && exit /b 0
for %%d in ("%EMSDK%" "%USERPROFILE%\emsdk" "C:\emsdk" "%~dp0..\..\..\emsdk") do (
  if exist "%%~d\emsdk_env.bat" (
    call "%%~d\emsdk_env.bat" >nul 2>nul
    exit /b 0
  )
)
exit /b 0
