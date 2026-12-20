$ErrorActionPreference = 'Stop'
$root = 'C:\Users\a1395\.gemini\antigravity\scratch\oide-native'
$mingwSrc = 'D:\mingw64'
$stage = Join-Path $root 'installer_stage'
$dst = Join-Path $stage 'mingw64'
$gccVer = '16.1.0'
$triple = 'x86_64-w64-mingw32'

if (Test-Path $stage) { Remove-Item $stage -Recurse -Force }
New-Item -ItemType Directory -Force -Path $dst | Out-Null

Write-Output "[1/4] Compiling latest OIDE.exe into staging..."
Push-Location $root
& windres src\resource.rc -O coff -o src\resource.res
if ($LASTEXITCODE -ne 0) { throw "windres failed" }
& g++ -O2 -std=c++17 -mwindows -municode -static -static-libgcc -static-libstdc++ -s src\main.cpp src\resource.res -o "$stage\OIDE.exe" -lgdiplus -ldwmapi -lcomctl32 -lcomdlg32 -lshell32 -lole32 -lwinhttp
if ($LASTEXITCODE -ne 0) { throw "OIDE.exe compilation failed" }
Pop-Location

Write-Output "[2/4] Copying trimmed MinGW-w64 C/C++ toolchain..."
# 1. bin (core C/C++ drivers + runtime DLLs)
New-Item -ItemType Directory -Force -Path "$dst\bin" | Out-Null
$binFiles = @(
  'g++.exe','gcc.exe','c++.exe','cpp.exe','as.exe','ld.exe','ld.bfd.exe','ar.exe','nm.exe','ranlib.exe','strip.exe','gdb.exe',
  'libstdc++-6.dll','libgcc_s_seh-1.dll','libwinpthread-1.dll','libiconv-2.dll','libintl-8.dll',
  'libgmp-10.dll','libmpfr-6.dll','libmpc-3.dll','libisl-23.dll','libzstd.dll','libz.dll','zlib1.dll',
  'libssp-0.dll','libatomic-1.dll','libquadmath-0.dll','libgomp-1.dll',
  'libexpat-1.dll','liblzma-5.dll','libmman.dll','libncursesw6.dll','libsource-highlight-4.dll','xxhash.dll','libpython3.9.dll'
)
foreach ($f in $binFiles) {
  $p = Join-Path "$mingwSrc\bin" $f
  if (Test-Path $p) { Copy-Item $p "$dst\bin\" -Force }
}
Get-ChildItem "$mingwSrc\bin" -Filter 'libboost_regex*.dll' -ErrorAction SilentlyContinue | Copy-Item -Destination "$dst\bin\" -Force
Get-ChildItem "$mingwSrc\bin" -Filter 'libicu*.dll' -ErrorAction SilentlyContinue | Copy-Item -Destination "$dst\bin\" -Force

# 2. include/c++
if (Test-Path "$mingwSrc\include\c++") {
  New-Item -ItemType Directory -Force -Path "$dst\include" | Out-Null
  Copy-Item "$mingwSrc\include\c++" "$dst\include\" -Recurse -Force
}

# 3. top-level lib (libstdc++, libgcc_s, libsupc++, libwinpthread, etc.) + lib/gcc/<triple>/<ver>
New-Item -ItemType Directory -Force -Path "$dst\lib" | Out-Null
foreach ($pat in @('libstdc++*','libsupc++*','libgcc*','libwinpthread*','libssp*','libatomic*','libquadmath*','libgomp*','libmingw*','libmoldname*','libmsvcrt*')) {
  Get-ChildItem "$mingwSrc\lib" -File -Filter $pat -ErrorAction SilentlyContinue | Copy-Item -Destination "$dst\lib\" -Force
}

$libGccDst = "$dst\lib\gcc\$triple\$gccVer"
New-Item -ItemType Directory -Force -Path $libGccDst | Out-Null
& robocopy "$mingwSrc\lib\gcc\$triple\$gccVer" $libGccDst /E /XD finclude /XF *fortran* *objc* /NFL /NDL /NJH /NJS /NC /NS | Out-Null

# 3.5 精简版 lib/python3.9（供内置 gdb.exe 独立运行）
if (Test-Path "$mingwSrc\lib\python3.9") {
  New-Item -ItemType Directory -Force -Path "$dst\lib\python3.9" | Out-Null
  & robocopy "$mingwSrc\lib\python3.9" "$dst\lib\python3.9" /E /XD test ensurepip idlelib tkinter pydoc_data lib2to3 distutils unittest __pycache__ /NFL /NDL /NJH /NJS /NC /NS | Out-Null
}

# 4. libexec/gcc/<triple>/<ver> (C/C++ compiler backends only: cc1plus, cc1, collect2 + DLLs)
$libexecDst = "$dst\libexec\gcc\$triple\$gccVer"
New-Item -ItemType Directory -Force -Path $libexecDst | Out-Null
foreach ($f in @('cc1plus.exe','cc1.exe','collect2.exe','liblto_plugin.dll')) {
  $p = Join-Path "$mingwSrc\libexec\gcc\$triple\$gccVer" $f
  if (Test-Path $p) { Copy-Item $p $libexecDst -Force }
}
Get-ChildItem "$mingwSrc\libexec\gcc\$triple\$gccVer" -Filter '*.dll' | Copy-Item -Destination $libexecDst -Force

# 5. target/bin, target/include, target/lib
New-Item -ItemType Directory -Force -Path "$dst\$triple\bin" | Out-Null
foreach ($f in @('as.exe','ld.exe','ld.bfd.exe','ar.exe','nm.exe','ranlib.exe','strip.exe')) {
  $p = Join-Path "$mingwSrc\$triple\bin" $f
  if (Test-Path $p) { Copy-Item $p "$dst\$triple\bin\" -Force }
}
Get-ChildItem "$mingwSrc\$triple\bin" -Filter '*.dll' | Copy-Item -Destination "$dst\$triple\bin\" -Force

& robocopy "$mingwSrc\$triple\include" "$dst\$triple\include" /E /NFL /NDL /NJH /NJS /NC /NS | Out-Null
& robocopy "$mingwSrc\$triple\lib" "$dst\$triple\lib" /E /XF *fortran* *objc* /NFL /NDL /NJH /NJS /NC /NS | Out-Null

$rawMB = [math]::Round(((Get-ChildItem $stage -Recurse -File | Measure-Object Length -Sum).Sum / 1MB), 1)
Write-Output "Staged bundle size (uncompressed): $rawMB MB"

Write-Output "[3/4] Testing isolated C++ compile & run (simulating clean PC with no D:\mingw64 in PATH)..."
$oldPath = $env:PATH
try {
  $env:PATH = "$dst\bin;C:\Windows\System32"
  $testCpp = "$env:TEMP\oide_bundle_test.cpp"
  $testExe = "$env:TEMP\oide_bundle_test.exe"
  Set-Content -Path $testCpp -Value "#include <bits/stdc++.h>`nusing namespace std;`nint main(){ vector<int> v={3,1,2}; sort(v.begin(),v.end()); cout << v[0]+v[2] << '\n'; return 0; }"
  & "$dst\bin\g++.exe" $testCpp -o $testExe -std=c++17 -O2
  if ($LASTEXITCODE -ne 0) { throw "Isolated g++ compile failed!" }
  $out = & $testExe
  if ($out.Trim() -ne '4') { throw "Unexpected test output: $out" }
  Write-Output "Isolated C++17 <bits/stdc++.h> test PASSED! Output=$out"
  Remove-Item $testCpp,$testExe -Force -ErrorAction SilentlyContinue
} finally {
  $env:PATH = $oldPath
}

Write-Output "[4/4] Compressing payload.tar.gz..."
New-Item -ItemType Directory -Force -Path "$root\installer" | Out-Null
$payload = "$root\installer\payload.tar.gz"
if (Test-Path $payload) { Remove-Item $payload -Force }
Push-Location $stage
& tar.exe -czf $payload OIDE.exe mingw64
if ($LASTEXITCODE -ne 0) { throw "tar compression failed" }
Pop-Location

$gzMB = [math]::Round(((Get-Item $payload).Length / 1MB), 2)
Write-Output "PAYLOAD_READY: $payload ($gzMB MB)"
