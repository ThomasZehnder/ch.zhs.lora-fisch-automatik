@echo off
rem Baut die Fischmonitor-App (Debug-APK) und kopiert sie nach data\master\fischmonitor.apk.
rem Danach Dateisystem auf den Master laden: pio run -e lolin32_master_ota -t uploadfs
rem
rem Voraussetzung: Android Studio installiert und einmal gestartet (Einrichtung lädt das SDK).
rem Gradle-Version wie in gradle\wrapper\gradle-wrapper.properties (gleich wie Android Studio),
rem aus dem Gradle-Cache genommen, fehlt sie, lädt das Skript sie herunter.
setlocal EnableExtensions
chcp 65001 >nul

set "ROOT=%~dp0"
set "GRADLE_VERSION="
for /f "tokens=2 delims=-" %%V in ('findstr /b "distributionUrl" "%ROOT%gradle\wrapper\gradle-wrapper.properties"') do set "GRADLE_VERSION=%%V"
if not defined GRADLE_VERSION (
  echo FEHLER: Gradle-Version in gradle\wrapper\gradle-wrapper.properties nicht gefunden.
  goto :fehler
)
echo Gradle %GRADLE_VERSION%
set "APK=%ROOT%app\build\outputs\apk\debug\app-debug.apk"
set "ZIEL=%ROOT%..\data\master\fischmonitor.apk"

rem ---------- Java: JDK von Android Studio (das installierte JDK 25 ist für Gradle zu neu) ----------
set "STUDIO_JBR=%ProgramFiles%\Android\Android Studio\jbr"
if exist "%STUDIO_JBR%\bin\java.exe" (
  set "JAVA_HOME=%STUDIO_JBR%"
) else if not defined JAVA_HOME (
  echo FEHLER: Android Studio nicht gefunden unter "%ProgramFiles%\Android\Android Studio".
  echo         Installieren: winget install Google.AndroidStudio
  goto :fehler
)
set "PATH=%JAVA_HOME%\bin;%PATH%"

rem ---------- Android SDK ----------
if not defined ANDROID_HOME set "ANDROID_HOME=%LOCALAPPDATA%\Android\Sdk"
if not exist "%ANDROID_HOME%\platform-tools" if not exist "%ANDROID_HOME%\build-tools" (
  echo FEHLER: Android SDK nicht gefunden unter "%ANDROID_HOME%".
  echo         Android Studio einmal starten und die Einrichtung ^(Standard^) abschliessen.
  goto :fehler
)
rem local.properties zeigt Gradle das SDK, Android Studio legt sie sonst selbst an
if not exist "%ROOT%local.properties" (
  > "%ROOT%local.properties" echo sdk.dir=%ANDROID_HOME:\=/%
)

rem ---------- Gradle ----------
set "GRADLE="
for /d %%D in ("%USERPROFILE%\.gradle\wrapper\dists\gradle-%GRADLE_VERSION%-bin\*") do (
  if exist "%%D\gradle-%GRADLE_VERSION%\bin\gradle.bat" set "GRADLE=%%D\gradle-%GRADLE_VERSION%\bin\gradle.bat"
)
if not defined GRADLE (
  set "GRADLE_DIR=%ROOT%.gradle-dist"
  if not exist "%ROOT%.gradle-dist\gradle-%GRADLE_VERSION%\bin\gradle.bat" (
    echo Lade Gradle %GRADLE_VERSION% herunter ...
    if not exist "%ROOT%.gradle-dist" mkdir "%ROOT%.gradle-dist"
    curl -fL -o "%ROOT%.gradle-dist\gradle.zip" "https://services.gradle.org/distributions/gradle-%GRADLE_VERSION%-bin.zip" || goto :fehler
    tar -xf "%ROOT%.gradle-dist\gradle.zip" -C "%ROOT%.gradle-dist" || goto :fehler
    del "%ROOT%.gradle-dist\gradle.zip"
  )
  set "GRADLE=%ROOT%.gradle-dist\gradle-%GRADLE_VERSION%\bin\gradle.bat"
)

rem ---------- Bauen ----------
echo Baue Fischmonitor ...
call "%GRADLE%" -p "%ROOT%." --console=plain assembleDebug || goto :fehler

if not exist "%APK%" (
  echo FEHLER: APK nicht gefunden: "%APK%"
  goto :fehler
)
copy /y "%APK%" "%ZIEL%" >nul || goto :fehler
for %%F in ("%ZIEL%") do echo OK: %%~fF ^(%%~zF Bytes^)
echo Jetzt Dateisystem auf den Master laden: pio run -e lolin32_master_ota -t uploadfs
endlocal
exit /b 0

:fehler
echo Abbruch.
endlocal
exit /b 1
