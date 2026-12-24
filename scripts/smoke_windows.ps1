# PlanetPort - Android and Windows builds of the Azahar 3DS emulator.
# Copyright 2026 PlanetPort contributors. Licensed under GPLv2 or any later version.
#
# Opens PlanetPort.exe, checks that it stays open and takes a screenshot of the desktop.
# It does not run a game: speed, graphics and sound need a real PC.
#
#   powershell scripts/smoke_windows.ps1 -Folder PlanetPort -Screenshot windows.png

param(
    [Parameter(Mandatory = $true)][string]$Folder,
    [Parameter(Mandatory = $true)][string]$Screenshot
)
$ErrorActionPreference = "Stop"

$process = Start-Process -FilePath (Join-Path (Resolve-Path $Folder) "PlanetPort.exe") -PassThru
Start-Sleep -Seconds 20

Add-Type -AssemblyName System.Windows.Forms, System.Drawing
$bounds = [System.Windows.Forms.Screen]::PrimaryScreen.Bounds
$bitmap = New-Object System.Drawing.Bitmap $bounds.Width, $bounds.Height
$graphics = [System.Drawing.Graphics]::FromImage($bitmap)
$graphics.CopyFromScreen($bounds.Location, [System.Drawing.Point]::Empty, $bounds.Size)
$bitmap.Save([System.IO.Path]::GetFullPath((Join-Path (Get-Location) $Screenshot)))

$process.Refresh()
if ($process.HasExited) { throw "PlanetPort.exe closed with code $($process.ExitCode)" }
$title = $process.MainWindowTitle
Stop-Process -Id $process.Id
if (-not $title) { throw "PlanetPort.exe did not open a window" }
Write-Host "==> PlanetPort.exe opens and stays open (window: $title)"
