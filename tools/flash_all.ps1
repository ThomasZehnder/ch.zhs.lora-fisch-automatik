<#
.SYNOPSIS
  Aktualisiert Slave (USB/COM) und Master (WLAN/OTA): jeweils Firmware und Webfrontend (LittleFS).

.DESCRIPTION
  Ablauf:
    1. Slave:  pio run -e lolin32_slave      -t upload / -t uploadfs   (COM-Port aus platformio.ini)
    2. Master: pio run -e lolin32_master_ota -t upload / -t uploadfs   (fischmaster.local)
  Bricht beim ersten Fehler ab.

  OTA-Passwort: aus der Umgebungsvariable FISCH_OTA_PW. Ist sie nicht gesetzt, fragt das
  Skript danach. Das Passwort gilt nur für diesen Lauf und wird nirgends gespeichert.

  Vorher den Seriellen Monitor schliessen, sonst ist der COM-Port belegt.

  OTA-Timeout: espota.py meldet manchmal einen Fehler, obwohl das Update geklappt hat
  (der Master startet neu, bevor sein "OK" ankommt). Das Skript fragt dann die Laufzeit
  des Masters über http://<MasterHost>/log ab. Ist sie kürzer als die Zeit seit dem
  Upload-Start, ist der Master neu gestartet: Das Update gilt als erfolgreich.
  ArduinoOTA startet nur nach einem erfolgreichen Update neu.

.EXAMPLE
  .\tools\flash_all.ps1
  .\tools\flash_all.ps1 -NurMaster
  .\tools\flash_all.ps1 -NurSlave -OhneDateisystem
#>
[CmdletBinding()]
param(
  [switch]$NurSlave,         # nur den Slave aktualisieren
  [switch]$NurMaster,        # nur den Master aktualisieren
  [switch]$OhneDateisystem,  # nur Firmware, kein uploadfs
  [string]$MasterHost = 'fischmaster.local'  # wie upload_port in platformio.ini
)

$ErrorActionPreference = 'Stop'

if ($NurSlave -and $NurMaster) {
  Write-Host 'FEHLER: -NurSlave und -NurMaster schliessen sich aus.' -ForegroundColor Red
  exit 1
}

# Projektordner = übergeordneter Ordner von tools/. Kein Set-Location: das würde den
# Arbeitsordner des aufrufenden Terminals dauerhaft ändern. pio bekommt -d <Projekt>.
$projekt = Split-Path -Parent $PSScriptRoot

# pio suchen: zuerst im PATH, sonst in der PlatformIO-Installation von VS Code
$pio = (Get-Command pio -ErrorAction SilentlyContinue).Source
if (-not $pio) {
  $kandidat = Join-Path $env:USERPROFILE '.platformio\penv\Scripts\pio.exe'
  if (Test-Path $kandidat) { $pio = $kandidat }
}
if (-not $pio) {
  Write-Host 'FEHLER: pio nicht gefunden (weder im PATH noch in %USERPROFILE%\.platformio).' -ForegroundColor Red
  exit 1
}

# Führt einen pio-Schritt aus und bricht bei Fehler ab
function Invoke-PioSchritt([string]$titel, [string[]]$argumente) {
  Write-Host ''
  Write-Host "=== $titel ===" -ForegroundColor Cyan
  & $pio @argumente -d $projekt
  if ($LASTEXITCODE -ne 0) {
    Write-Host "FEHLER bei: $titel (Exit-Code $LASTEXITCODE)" -ForegroundColor Red
    exit $LASTEXITCODE
  }
}

# Laufzeit des Masters in s aus GET /log ("now" = millis()), $null wenn nicht erreichbar
function Get-MasterLaufzeit {
  try {
    $r = Invoke-RestMethod -Uri "http://$MasterHost/log" -TimeoutSec 3
    return [double]$r.now / 1000.0
  } catch {
    return $null
  }
}

# Wartet, bis der Master nach dem Upload neu gestartet und wieder erreichbar ist:
# Laufzeit kürzer als die Zeit seit $t0. Liefert $true / $false (Timeout) und
# in $script:letzteLaufzeit die zuletzt gelesene Laufzeit ($null = nie erreichbar).
function Wait-MasterNeustart([datetime]$t0, [int]$timeoutS) {
  $script:letzteLaufzeit = $null
  $bis = (Get-Date).AddSeconds($timeoutS)
  while ((Get-Date) -lt $bis) {
    $lz = Get-MasterLaufzeit
    if ($null -ne $lz) {
      $script:letzteLaufzeit = $lz
      if ($lz -lt ((Get-Date) - $t0).TotalSeconds) { return $true }
    }
    Start-Sleep -Seconds 2
  }
  return $false
}

# OTA-Schritt. Massgebend ist der Neustart des Masters, nicht der Exit-Code von espota:
# espota meldet manchmal einen Timeout, obwohl das Update übernommen wurde.
function Invoke-OtaSchritt([string]$titel, [string[]]$argumente) {
  Write-Host ''
  Write-Host "=== $titel ===" -ForegroundColor Cyan
  $t0 = Get-Date
  & $pio @argumente -d $projekt
  $code = $LASTEXITCODE
  if ($code -ne 0) {
    Write-Host ''
    Write-Host "espota meldet einen Fehler (Exit-Code $code). Prüfe, ob der Master trotzdem neu gestartet ist ..." -ForegroundColor Yellow
  } else {
    Write-Host 'Warte auf den Neustart des Masters ...'
  }

  if (Wait-MasterNeustart $t0 90) {
    $hinweis = if ($code -ne 0) { ', nur die Rückmeldung an espota fehlte' } else { '' }
    Write-Host ("Master neu gestartet (Laufzeit {0:N0} s): Update erfolgreich{1}." -f $script:letzteLaufzeit, $hinweis) -ForegroundColor Green
    return
  }

  if ($null -eq $script:letzteLaufzeit) {
    Write-Host "FEHLER bei: $titel. Master unter http://$MasterHost/ nicht mehr erreichbar." -ForegroundColor Red
  } else {
    Write-Host ("FEHLER bei: $titel. Master läuft seit {0:N0} s, also kein Neustart: Update nicht übernommen." -f $script:letzteLaufzeit) -ForegroundColor Red
    Write-Host 'Im Logger des Masters steht der Grund (Zeile "FEHLER OTA").' -ForegroundColor Red
  }
  exit 1
}

$start = Get-Date

# ---------- Slave über USB ----------
if (-not $NurMaster) {
  Invoke-PioSchritt 'Slave: Firmware (USB)' @('run', '-e', 'lolin32_slave', '-t', 'upload')
  if (-not $OhneDateisystem) {
    Invoke-PioSchritt 'Slave: Webfrontend (USB)' @('run', '-e', 'lolin32_slave', '-t', 'uploadfs')
  }
}

# ---------- Master über OTA ----------
if (-not $NurSlave) {
  # Terminals, die vor dem Setzen der Benutzervariable gestartet wurden, kennen sie
  # noch nicht: dann direkt aus den Windows-Benutzereinstellungen lesen
  if (-not $env:FISCH_OTA_PW) {
    $ausBenutzer = [Environment]::GetEnvironmentVariable('FISCH_OTA_PW', 'User')
    if ($ausBenutzer) { $env:FISCH_OTA_PW = $ausBenutzer }
  }
  $pwGesetzt = [bool]$env:FISCH_OTA_PW
  if (-not $pwGesetzt) {
    $sicher = Read-Host 'OTA-Passwort des Masters (OTA_PASSWORD)' -AsSecureString
    $bstr = [Runtime.InteropServices.Marshal]::SecureStringToBSTR($sicher)
    try {
      $env:FISCH_OTA_PW = [Runtime.InteropServices.Marshal]::PtrToStringBSTR($bstr)
    } finally {
      [Runtime.InteropServices.Marshal]::ZeroFreeBSTR($bstr)
    }
  }
  try {
    if ($null -eq (Get-MasterLaufzeit)) {
      Write-Host "FEHLER: Master unter http://$MasterHost/ nicht erreichbar, OTA nicht möglich." -ForegroundColor Red
      exit 1
    }
    Invoke-OtaSchritt 'Master: Firmware (OTA)' @('run', '-e', 'lolin32_master_ota', '-t', 'upload')
    if (-not $OhneDateisystem) {
      # Kurz Reserve, bis neben dem Webserver auch OTA nach dem Neustart bereit ist
      Start-Sleep -Seconds 3
      Invoke-OtaSchritt 'Master: Webfrontend (OTA)' @('run', '-e', 'lolin32_master_ota', '-t', 'uploadfs')
    }
  } finally {
    # Selbst eingegebenes Passwort nicht in der Sitzung stehen lassen
    if (-not $pwGesetzt) { Remove-Item Env:FISCH_OTA_PW -ErrorAction SilentlyContinue }
  }
}

$dauer = [int]((Get-Date) - $start).TotalSeconds
Write-Host ''
Write-Host "Fertig in $dauer s." -ForegroundColor Green
