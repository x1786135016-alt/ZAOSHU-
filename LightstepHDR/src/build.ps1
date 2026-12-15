# Requires x64 MSYS2 UCRT64 GCC / windres and Rust stable (Windows GNU ABI).
param([switch]$Test,[switch]$Preview,[switch]$Stage)
$ErrorActionPreference = 'Stop'
Push-Location $PSScriptRoot
try {
    $work = '../build-support'
    $exe = if ($Stage) { "$work/LightstepHDR.exe" } else { '../LightstepHDR.exe' }
    New-Item -ItemType Directory -Force $work | Out-Null
    cargo.exe build --locked --release --target x86_64-pc-windows-gnu --target-dir ../build-support/output
    if ($LASTEXITCODE -ne 0) { throw 'Rust build failed.' }
    $flags = @('-std=c++17','-DUNICODE','-D_UNICODE','-DNOMINMAX','-D_WIN32_WINNT=0x0A00',
               '-static','-Os','-s','-ffunction-sections','-fdata-sections','-Wl,--gc-sections',
               '-Wl,--dynamicbase,--nxcompat,--high-entropy-va','-finput-charset=UTF-8')
    $libraries = @('../build-support/output/x86_64-pc-windows-gnu/release/libdisplays.a',
               '-ladvapi32','-lbcrypt','-luser32','-lshell32','-lntdll','-luserenv','-lws2_32',
               '-lbcryptprimitives','-lole32','-lgdi32','-lversion','-lgdiplus','-lcomctl32',
               '-ldwmapi','-luuid','-lsynchronization')
    if ($Preview) {
        g++.exe @flags preview.cpp @libraries -o ../build-support/preview.exe
        if ($LASTEXITCODE -ne 0) { throw 'Preview build failed.' }
        & ../build-support/preview.exe
        if ($LASTEXITCODE -ne 0) { throw 'Preview failed.' }
    }
    windres.exe -c 65001 -i lightstep.rc -o ../build-support/dialogs.o
    if ($LASTEXITCODE -ne 0) { throw 'Resource compilation failed.' }
    g++.exe @flags -municode -mwindows app.cpp ../build-support/dialogs.o @libraries -o $exe
    if ($LASTEXITCODE -ne 0) { throw 'C++ application build failed.' }
    if ($Test) {
        foreach ($name in 'check','tests') {
            $target = "$work/$name.exe"
            g++.exe @flags "$name.cpp" ../build-support/dialogs.o @libraries -o $target
            if ($LASTEXITCODE -ne 0) { throw "Could not compile $name" }
            & $target
            if ($LASTEXITCODE -ne 0) { throw "$name failed" }
        }
        $process = Start-Process -FilePath (Resolve-Path -LiteralPath $exe).Path -ArgumentList '--check' -PassThru -Wait -WindowStyle Hidden
        if ($process.ExitCode -ne 0) { throw "Offline EXE check failed. Code $($process.ExitCode)" }
        Write-Output 'OK: release EXE offline check'
    }
    Get-FileHash -Algorithm SHA256 -LiteralPath $exe
} finally {
    Pop-Location
}

