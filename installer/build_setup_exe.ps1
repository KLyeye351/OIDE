$ErrorActionPreference = 'Stop'
$root = 'C:\Users\a1395\.gemini\antigravity\scratch\oide-native'
$stub = "$root\installer\setup_stub.exe"
$payload = "$root\installer\payload.tar.gz"
$outExe = "$root\OIDE_Setup.exe"

if (-not (Test-Path $payload)) {
  throw "payload.tar.gz not found. Run build_bundle.ps1 first."
}

Write-Output "[1/2] Compiling native Win32 Fluent installer stub..."
Push-Location $root
& windres src\resource.rc -O coff -o src\resource.res
if ($LASTEXITCODE -ne 0) { throw "windres failed" }
& g++ -O2 -std=c++17 -mwindows -municode -static -static-libgcc -static-libstdc++ -s "$root\installer\setup_main.cpp" "$root\src\resource.res" -o $stub -lgdiplus -ldwmapi -lshell32 -lole32 -luuid
Pop-Location
if ($LASTEXITCODE -ne 0) { throw "setup_stub.exe compilation failed" }

Write-Output "[2/2] Assembling single-file OIDE_Setup.exe..."
$stubBytes = [System.IO.File]::ReadAllBytes($stub)
$payloadOffset = [uint64]$stubBytes.Length

$fsOut = [System.IO.File]::Create($outExe)
try {
  $fsOut.Write($stubBytes, 0, $stubBytes.Length)
  $fsIn = [System.IO.File]::OpenRead($payload)
  try {
    $fsIn.CopyTo($fsOut)
  } finally {
    $fsIn.Dispose()
  }
  $magic = [System.Text.Encoding]::ASCII.GetBytes("OIDEINST")
  $offsetBytes = [System.BitConverter]::GetBytes($payloadOffset)
  $fsOut.Write($magic, 0, 8)
  $fsOut.Write($offsetBytes, 0, 8)
} finally {
  $fsOut.Dispose()
}

$mb = [math]::Round(((Get-Item $outExe).Length / 1MB), 2)
Write-Output "SETUP_READY: $outExe ($mb MB)"
