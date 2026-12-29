# Pone 64 KB de pila en la cabecera de PocketGage.exe (el enlazador deja 8 KB y no alcanzan).
# Sets a 64 KB stack in the header of PocketGage.exe (the linker leaves 8 KB, which is not enough).
#   powershell -ExecutionPolicy Bypass -File tools\pila64k.ps1 build\PocketGage.exe
param([Parameter(Mandatory=$true)][string]$Exe)
$Exe = (Resolve-Path -LiteralPath $Exe).Path
$B = [IO.File]::ReadAllBytes($Exe)
if ([Text.Encoding]::ASCII.GetString($B, 16, 4) -ne 'EPOC') { throw 'No es un ejecutable de N-Gage / not an N-Gage executable' }
$Old = [BitConverter]::ToInt32($B, 64)
[Array]::Copy([BitConverter]::GetBytes([int]65536), 0, $B, 64, 4)
[IO.File]::WriteAllBytes($Exe, $B)
Write-Host "Pila / stack: $Old -> 65536"
