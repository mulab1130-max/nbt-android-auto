param([string]$BuildRoot = "")
# Rebuild only the AA artifacts changed relative to F11 CID RC3.
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot
$env:QNX_HOST = 'C:/QNX650/host/win32/x86'
$env:QNX_TARGET = 'C:/QNX650/target/qnx6'
if (!$env:QNX_CONFIGURATION) { $env:QNX_CONFIGURATION = 'C:\Program Files (x86)\QNX Software Systems' }
$env:PATH = "$env:QNX_HOST/usr/bin;$env:PATH"
if (!$BuildRoot) { $BuildRoot = "$root/build" }
$out = "$BuildRoot/most2"
New-Item -ItemType Directory -Force -Path $out | Out-Null
Push-Location "$root/src/android_auto/knob"
try {
    qcc.exe "-V4.4.2,gcc_ntox86_cpp-ne" -DF11_CID "-Wc,-march=i486" -O2 -Wall -Wextra -shared -fPIC -fno-exceptions -fno-rtti "-Wl,-z,defs" "$root/src/idrive/aa_entry_plugin.cpp" -o "$out/libNbtAndroidAutoMain.so" "-L$root/local/hmi-libs" "-lAppFramework.A" "-lCoreFramework.A"
    if ($LASTEXITCODE) { throw 'F11 CID plugin build failed' }
    qcc.exe "-V4.4.2,gcc_ntox86_cpp" -lang-c++ -O1 -Wall -D_QNX_SOURCE "-Wc,-std=gnu++0x" -Iref nbt_cluster.cpp ref/dsi_client.cpp ref/most/client.cpp -o "$out/nbt_cluster" -lm
    if ($LASTEXITCODE) { throw 'cluster build failed' }
    qcc.exe "-V4.4.2,gcc_ntox86_cpp" -lang-c++ -O1 -Wall -D_QNX_SOURCE "-Wc,-std=gnu++0x" -Iref nbt_knob.cpp ref/dsi_client.cpp ref/most/client.cpp ref/car/ccs_input.cpp -o "$out/nbt_knob" -lm
    if ($LASTEXITCODE) { throw 'knob build failed' }
    # Use headers and QNX static libraries from the same completed full build.
    $ff = Get-ChildItem "$root/build/qnx-build-*/work/ffmpeg-lib/libavcodec.a" |
        Where-Object { Test-Path "$($_.DirectoryName)/include/libavutil/avconfig.h" } |
        Sort-Object FullName -Descending | Select-Object -First 1
    if (!$ff) { throw 'Run the full QNX build with FFmpeg first' }
    $lib = $ff.DirectoryName
    $work = Split-Path $lib
    qcc.exe "-V4.4.2,gcc_ntox86" -O2 -Wall -Wextra "-Wc,-std=gnu99" "-I$lib/include" "-I$work/ffmpeg" "$root/src/android_auto/decoder/nbt_decoder.c" "$lib/libavcodec.a" "$lib/libavutil.a" -lm -o "$out/nbt_decoder"
    if ($LASTEXITCODE) { throw 'AA decoder build failed' }
    if ((Test-Path "$work/libnbt_aa_core.a") -and (Test-Path "$work/oneplus_aoa.o") -and (Test-Path "$work/core/aa_cryptor.o")) {
        Push-Location "$root/src/android_auto"
        try {
            qcc.exe "-V4.4.2,gcc_ntox86_cpp" -lang-c++ -O1 -Wall -D_QNX_SOURCE "-Wc,-std=gnu++0x" "-I$work/mbedtls-3.6.7/include" "-I$work/reference/src" "-I$work/reference/include" aa_video_capture.cpp aa_media_out.cpp aa_mic.cpp tls_usb_probe.cpp "$work/oneplus_aoa.o" "$work/core/aa_cryptor.o" "$work/libnbt_aa_core.a" "$work/mbedtls-3.6.7/library/libmbedtls.a" "$work/mbedtls-3.6.7/library/libmbedx509.a" "$work/mbedtls-3.6.7/library/libmbedcrypto.a" -lsocket -lm -lusbdi -o "$out/oneplus_native"
            if ($LASTEXITCODE) { throw 'oneplus_native build failed' }
        } finally { Pop-Location }
    } else {
        throw 'Missing prebuilt oneplus_native archives in latest qnx-build work dir'
    }
    qcc.exe "-V4.4.2,gcc_ntox86" -O2 -Wall -Wextra -fPIC "-Wc,-std=gnu99" -c "$root/src/idrive/f11_diag/qrcodegen.c" -o "$out/qrcodegen.o"
    if ($LASTEXITCODE) { throw 'qrcodegen build failed' }
    foreach ($entry in @(@(1,'Dpf'),@(2,'Dtc'),@(3,'Drive'),@(4,'Xdrive'))) {
        $mode, $name = $entry
        $extraObj = @()
        if ($mode -eq 2) { $extraObj = @("$out/qrcodegen.o") }
        qcc.exe "-V4.4.2,gcc_ntox86_cpp-ne" -O2 -Wall -Wextra -shared -fPIC -fno-exceptions -fno-rtti "-Wl,-z,defs" "-DF11_PLUGIN_MODE=$mode" "$root/src/idrive/f11_diag/f11_idrive_plugin.cpp" @extraObj -o "$out/libNbtF11$name.so" "-L$root/local/hmi-libs" "-lAppFramework.A" "-lCoreFramework.A" -lsocket -lm
        if ($LASTEXITCODE) { throw "$name plugin build failed" }
    }
    py "$root/src/idrive/f11_diag/make_f11_diag_resources.py" "$BuildRoot/f11_plugins"
    if ($LASTEXITCODE) { throw 'plugin resource generation failed' }
} finally { Pop-Location }
