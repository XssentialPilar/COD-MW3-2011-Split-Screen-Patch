param([string]$Sdk, [string]$Opus, [string]$OutputDir="$PSScriptRoot/bin", [switch]$Test)
$ErrorActionPreference='Stop'
if (!$Sdk) {
    $tmp=New-Item -ItemType Directory -Force -Path "$env:TEMP/mw3-sdl3-3.4.22"
    $archive=Join-Path $tmp.FullName 'SDL3-devel-3.4.22-mingw.tar.gz'
    if (!(Test-Path -LiteralPath $archive)) {
        Invoke-WebRequest -Uri 'https://github.com/libsdl-org/SDL/releases/download/release-3.4.22/SDL3-devel-3.4.22-mingw.tar.gz' -OutFile $archive
    }
    if ((Get-FileHash -LiteralPath $archive).Hash -ne 'ae41d22d9ce52214e9d691415caaa1205d9e3eedd0a903a87b0202dba73975c0') {throw 'SDL3 checksum failed'}
    tar -xzf $archive -C $tmp.FullName
    if ($LASTEXITCODE) {throw 'Unable to extract SDL3'}
    $Sdk="$tmp/SDL3-3.4.22/i686-w64-mingw32"
}
if (!$Opus) {
    $cache=(New-Item -ItemType Directory -Force -Path "$env:TEMP/mw3-opus").FullName
    $Opus="$cache/opus-1.6.1"
    $archive="$Opus.tar.gz"
    if (!(Test-Path -LiteralPath $archive)) {
        Invoke-WebRequest -Uri https://downloads.xiph.org/releases/opus/opus-1.6.1.tar.gz -OutFile $archive
    }
    if ((Get-FileHash -LiteralPath $archive).Hash -ne '6FFCB593207BE92584DF15B32466ED64BBEC99109F007C82205F0194572411A1') {throw 'Opus checksum failed'}
    tar -xzf $archive -C $cache
    if ($LASTEXITCODE) { throw 'Opus archive failed' }
}
$Opus=(Get-Item -LiteralPath $Opus).FullName.Replace('\','/')
# Keep local build paths out of Opus diagnostics embedded in the release DLL.
$opusBuild="$Opus/b32-release"
$map="-ffile-prefix-map=$Opus=opus"
cmake -S "$Opus" -B $opusBuild "-DCMAKE_C_FLAGS=$map" -G Ninja -DCMAKE_SYSTEM_NAME=Windows -DCMAKE_SYSTEM_PROCESSOR=i686 -DCMAKE_C_COMPILER=i686-w64-mingw32-gcc -DCMAKE_BUILD_TYPE=Release -DOPUS_BUILD_SHARED_LIBRARY=OFF -DOPUS_BUILD_TESTING=OFF -DOPUS_BUILD_PROGRAMS=OFF -DOPUS_BUILD_DEEP_PLC=OFF -DOPUS_BUILD_DRED=OFF -DOPUS_BUILD_OSCE=OFF -DOPUS_INSTALL_PKG_CONFIG_MODULE=OFF
if ($LASTEXITCODE) {throw 'Opus configuration failed'}
cmake --build $opusBuild --parallel 4
if ($LASTEXITCODE) {throw 'Opus build failed'}
$Sdk=(Get-Item -LiteralPath $Sdk).FullName
$bin=(New-Item -ItemType Directory -Path $OutputDir -Force).FullName
$opts=@('-std=c++17','-fno-exceptions','-fno-rtti','-O2','-Wall','-Wextra','-static','-Wl,--no-insert-timestamp','-s',"-ffile-prefix-map=$PSScriptRoot=pads","-ffile-prefix-map=$($PSScriptRoot.Replace('\','/'))=pads","-I$Sdk/include",
    "-I$Opus/include","$opusBuild/libopus.a","$Sdk/lib/libSDL3.dll.a",'-lole32','-luuid','-lcfgmgr32','-lksuser')
i686-w64-mingw32-g++ -shared "$PSScriptRoot/bridge.cpp" @opts -o "$bin/MW3Pads.dll"
if ($LASTEXITCODE) { throw 'MW3Pads build failed' }
Copy-Item -LiteralPath "$Opus/COPYING" -Destination "$bin/OPUS-LICENSE.txt"
Copy-Item -LiteralPath "$Sdk/bin/SDL3.dll" -Destination $bin
Copy-Item -LiteralPath "$Sdk/../LICENSE.txt" -Destination "$bin/SDL3-LICENSE.txt"
if (!(Test-Path -LiteralPath "$bin/pads.ini")) { Copy-Item -LiteralPath "$PSScriptRoot/pads.ini" -Destination $bin }
if ($Test) {
    i686-w64-mingw32-g++ "$PSScriptRoot/test.cpp" @opts -o "$bin/padtest.exe"
    if ($LASTEXITCODE) {throw 'Test build failed'}
    & "$bin/padtest.exe"
    if ($LASTEXITCODE) {throw "Test failed ($LASTEXITCODE)"}
}
