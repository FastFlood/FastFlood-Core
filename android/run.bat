@echo off
rem FastHazard for Android on this computer (README.md): builds the page of the app (wasm\run.py --build-only app, with
rem Emscripten from where it is installed) and the APK, and runs it on the phone that is connected or on the emulator of
rem Android Studio, with its log. Needs Android Studio (its SDK and its Java); the first run adds the Gradle wrapper.
rem   android\run.bat [run ^| build] [Gradle options, such as -PfhAvd=^<emulator^>]
rem   set FH_WEB_DIR=^<folder app\ of a web build^> first: that web build, as it is
setlocal
set "HERE=%~dp0"
for %%r in ("%~dp0..") do set "ROOT=%%~fr"

rem Java and the SDK: as set, else those of Android Studio
if not exist "%JAVA_HOME%\bin\java.exe" set "JAVA_HOME=%ProgramFiles%\Android\Android Studio\jbr"
if not exist "%JAVA_HOME%\bin\java.exe" (echo No Java: install Android Studio, or set JAVA_HOME& goto :fail)
if not exist "%ANDROID_HOME%\platform-tools\adb.exe" set "ANDROID_HOME=%LOCALAPPDATA%\Android\Sdk"
if not exist "%ANDROID_HOME%\platform-tools\adb.exe" (echo No Android SDK: start Android Studio once ^(it installs it^), or set ANDROID_HOME& goto :fail)

set "TASK=fhRun"
if /i "%~1"=="build" (set "TASK=assembleDebug"& shift)
if /i "%~1"=="run" shift

rem the page of the app
set "WEB=%FH_WEB_DIR%"
if defined WEB if "%WEB:~-1%"=="\" set "WEB=%WEB:~0,-1%"
if defined WEB goto :gradle
call "%ROOT%\tools\wasm\activate_emsdk.bat"
where py >nul 2>nul
if %errorlevel%==0 (py -3 "%ROOT%\wasm\run.py" app --build-only) else (python "%ROOT%\wasm\run.py" app --build-only)
if errorlevel 1 goto :fail
set "WEB=%ROOT%\build-wasm\wasm\app"

rem the Gradle wrapper, the first time: made with Gradle 8.14.3 (as CI), downloaded once
:gradle
if exist "%HERE%gradlew.bat" goto :run
set "GRADLE_HOME=%LOCALAPPDATA%\FastHazard\gradle-8.14.3"
if exist "%GRADLE_HOME%\bin\gradle.bat" goto :wrapper
echo Gradle 8.14.3, once, to make the wrapper: %GRADLE_HOME%
mkdir "%LOCALAPPDATA%\FastHazard" 2>nul
curl -fL -o "%TEMP%\gradle-8.14.3-bin.zip" https://services.gradle.org/distributions/gradle-8.14.3-bin.zip || goto :fail
tar -xf "%TEMP%\gradle-8.14.3-bin.zip" -C "%LOCALAPPDATA%\FastHazard" || goto :fail
del "%TEMP%\gradle-8.14.3-bin.zip"
:wrapper
call "%GRADLE_HOME%\bin\gradle.bat" -p "%HERE%." wrapper --gradle-version 8.14.3 || goto :fail

:run
call "%HERE%gradlew.bat" -p "%HERE%." %TASK% "-PfhWebDir=%WEB%" %1 %2 %3 %4 %5 %6 %7 %8 %9 || goto :fail
exit /b 0

:fail
pause
exit /b 1
