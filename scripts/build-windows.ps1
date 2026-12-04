param(
    [ValidateSet('x64-debug', 'x64-release', 'x64-debug-0.9.1', 'x64-release-0.9.1')]
    [string] $Preset = 'x64-debug',
    [switch] $SkipTests,
    [string[]] $SoundFontTestFiles
)

$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path -Parent $PSScriptRoot
Push-Location -LiteralPath $projectRoot
$previousTemp = $env:TEMP
$previousTmp = $env:TMP
try {
    New-Item -ItemType Directory -Force -Path "$projectRoot/out/tmp" | Out-Null
    $env:TEMP = "$projectRoot/out/tmp"
    $env:TMP = $env:TEMP

    if (-not (Get-Command cl.exe -ErrorAction SilentlyContinue)) {
        $vswhere = "${env:ProgramFiles(x86)}/Microsoft Visual Studio/Installer/vswhere.exe"
        if (-not (Test-Path -LiteralPath $vswhere)) {
            throw 'Visual Studio C++ Build Tools with Windows SDK are required.'
        }
        $vsPath = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
        if (-not $vsPath) { throw 'Install the Desktop development with C++ workload and Windows SDK.' }
        Import-Module "$vsPath/Common7/Tools/Microsoft.VisualStudio.DevShell.dll"
        Enter-VsDevShell -VsInstallPath $vsPath -SkipAutomaticLocation -DevCmdArguments '-arch=x64 -host_arch=x64' | Out-Null
    }

    $configureArgs = @('--preset', $Preset)
    if ($Preset -match '^x64-(debug|release)-0\.9\.1$') {
        $baselineCache = Join-Path $projectRoot "out/build/x64-$($Matches[1])/CMakeCache.txt"
        if (Test-Path -LiteralPath $baselineCache) {
            foreach ($line in Get-Content -LiteralPath $baselineCache) {
                if ($line -match '^(OPENDAW_INSTALLED_VST3_TEST_FILE|OPENDAW_SOUNDFONT_TEST_FILES):[^=]+=(.+)$') {
                    if ($Matches[1] -ne 'OPENDAW_SOUNDFONT_TEST_FILES' -or -not $PSBoundParameters.ContainsKey('SoundFontTestFiles')) {
                        $configureArgs += "-D$($Matches[1])=$($Matches[2])"
                    }
                }
            }
        }
    }
    if ($PSBoundParameters.ContainsKey('SoundFontTestFiles')) {
        $configureArgs += "-DOPENDAW_SOUNDFONT_TEST_FILES=$($SoundFontTestFiles -join ';')"
    }
    & cmake @configureArgs
    if ($LASTEXITCODE -ne 0) { throw 'CMake configure failed.' }
    & cmake --build --preset $Preset --parallel 4
    if ($LASTEXITCODE -ne 0) { throw 'Build failed.' }
    if (-not $SkipTests) {
        & ctest --preset $Preset
        if ($LASTEXITCODE -ne 0) { throw 'Tests failed.' }
    }
}
finally {
    $env:TEMP = $previousTemp
    $env:TMP = $previousTmp
    Pop-Location
}
