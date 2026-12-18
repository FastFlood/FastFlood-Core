@echo off
rem FastHazard for Android on this computer (README.md): builds the page of the app (wasm\run.py --build-only app, with
rem Emscripten from where it is installed) and the APK, and runs it on the phone that is connected or on the emulator of
rem Android Studio, with its log. Needs Android Studio (its SDK and its Java); the first run adds the Gradle wrapper.
rem   android\run.bat [run ^| build] [Gradle options, such as -PfhAvd=^<emulator^>]
rem   set FH_WEB_DIR=^<folder app\ of a web build^> first: that web build, as it is
setlocal
set "HERE=%~dp0"
for %%r in ("%~dp0..") do set "ROOT=%%~fr"

rem Java for Gradle 8 (as CI: Android plugin 8.13, Gradle 8.14), which runs on Java 17 to 24: the first of those of
rem FH_JAVA_HOME, Android Studio and JAVA_HOME, else a JDK 21 or 17 installed. (Newer Android Studios bring Java 25, on
rem which Gradle 8 stops at once.) The SDK: as set, else Android Studio's.
set "FHJ="
for %%j in ("%FH_JAVA_HOME%" "%ProgramFiles%\Android\Android Studio\jbr" "%JAVA_HOME%") do if not defined FHJ call :tryjava "%%~j"
if not defined FHJ for /d %%j in ("%ProgramFiles%\Eclipse Adoptium\jdk-21*" "%ProgramFiles%\Eclipse Adoptium\jdk-17*" "%ProgramFiles%\Microsoft\jdk-21*" "%ProgramFiles%\Microsoft\jdk-17*" "%ProgramFiles%\Java\jdk-21*" "%ProgramFiles%\Java\jdk-17*") do if not defined FHJ call :tryjava "%%~j"
if not defined FHJ (echo No Java 17 to 24 for Gradle 8: install Java 21 ^(winget install EclipseAdoptium.Temurin.21.JDK^), or set FH_JAVA_HOME& goto :fail)
set "JAVA_HOME=%FHJ%"
echo Java %FHJV%: %JAVA_HOME%
if not exist "%ANDROID_HOME%\platform-tools\adb.exe" set "ANDROID_HOME=%LOCALAPPDATA%\Android\Sdk"
if not exist "%ANDROID_HOME%\platform-tools\adb.exe" (echo No Android SDK: start Android Studio once, it installs it, or set ANDROID_HOME& goto :fail)

set "TASK=fhRun"
if /i "%~1"=="build" (set "TASK=assembleDebug"& shift)
if /i "%~1"=="run" shift

rem the page of the app
rem (a folder given: its full path, without a \ at the end)
set "WEB=%FH_WEB_DIR%"
if not defined WEB goto :webbuild
for %%w in ("%WEB%\.") do set "WEB=%%~fw"
goto :gradle
:webbuild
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

rem a Java home that Gradle 8 runs on: FHJ and FHJV (its version) set
:tryjava
if "%~1"=="" exit /b 0
if not exist "%~1\bin\java.exe" exit /b 0
set "V="
for /f "tokens=3" %%v in ('call "%~1\bin\java.exe" -XshowSettings:properties -version 2^>^&1 ^| findstr /c:"java.specification.version"') do set "V=%%v"
if not defined V exit /b 0
if %V% LSS 17 exit /b 0
if %V% GTR 24 exit /b 0
set "FHJ=%~1"
set "FHJV=%V%"
exit /b 0
