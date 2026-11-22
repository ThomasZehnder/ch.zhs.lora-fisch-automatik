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

.EXAMPLE
  .\tools\flash_all.ps1
  .\tools\flash_all.ps1 -NurMaster
  .\tools\flash_all.ps1 -NurSlave -OhneDateisystem
#>
[CmdletBinding()]
param(
  [switch]$NurSlave,         # nur den Slave aktualisieren
  [switch]$NurMaster,        # nur den Master aktualisieren
  [switch]$OhneDateisystem   # nur Firmware, kein uploadfs
)

$ErrorActionPreference = 'Stop'

if ($NurSlave -and $NurMaster) {
  Write-Host 'FEHLER: -NurSlave und -NurMaster schliessen sich aus.' -ForegroundColor Red
  exit 1
}

# Projektordner = übergeordneter Ordner von tools/
$projekt = Split-Path -Parent $PSScriptRoot
Set-Location $projekt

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
  & $pio @argumente
  if ($LASTEXITCODE -ne 0) {
    Write-Host "FEHLER bei: $titel (Exit-Code $LASTEXITCODE)" -ForegroundColor Red
    exit $LASTEXITCODE
  }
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
    Invoke-PioSchritt 'Master: Firmware (OTA)' @('run', '-e', 'lolin32_master_ota', '-t', 'upload')
    if (-not $OhneDateisystem) {
      # Nach dem Firmware-Update startet der Master neu und braucht etwas, bis WLAN und OTA bereit sind
      Write-Host 'Warte 20 s auf den Neustart des Masters ...'
      Start-Sleep -Seconds 20
      Invoke-PioSchritt 'Master: Webfrontend (OTA)' @('run', '-e', 'lolin32_master_ota', '-t', 'uploadfs')
    }
  } finally {
    # Selbst eingegebenes Passwort nicht in der Sitzung stehen lassen
    if (-not $pwGesetzt) { Remove-Item Env:FISCH_OTA_PW -ErrorAction SilentlyContinue }
  }
}

$dauer = [int]((Get-Date) - $start).TotalSeconds
Write-Host ''
Write-Host "Fertig in $dauer s." -ForegroundColor Green
