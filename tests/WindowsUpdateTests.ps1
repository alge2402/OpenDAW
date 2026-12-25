param(
    [Parameter(Mandatory)] [string] $Baseline,
    [Parameter(Mandatory)] [string] $Portable,
    [Parameter(Mandatory)] [string] $Output,
    [string] $Installer
)
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot/WindowsUpdatePathHelpers.ps1"
$repository = Split-Path -Parent $PSScriptRoot
$root = [IO.Path]::GetFullPath($Output)
New-Item -ItemType Directory -Path $root | Out-Null
$fixture = Join-Path $root 'isolated installation'
$payload = Join-Path $root 'payload'
$profile = Join-Path $root 'profile'
New-Item -ItemType Directory -Path $profile | Out-Null
Expand-Archive -LiteralPath $Portable -DestinationPath $payload
Copy-Item -LiteralPath $Baseline -Destination $fixture -Recurse
$baseInfo = Get-Content -LiteralPath (Join-Path $fixture 'BUILD_INFO.json') -Raw | ConvertFrom-Json
$fromVersion = $baseInfo.productVersion
if ($fromVersion -notin @('1.0.0','1.0.1')) { throw 'The test requires a 1.0.0 or 1.0.1 payload.' }
$targetInfo = Get-Content -LiteralPath (Join-Path $payload 'BUILD_INFO.json') -Raw | ConvertFrom-Json
if ($targetInfo.buildRevision -eq $baseInfo.buildRevision) { throw 'Target must be a different build revision.' }

$testKey = 'HKCU:\Software\OpenDAWUpdateQA-' + [Guid]::NewGuid().ToString('N')
$installedKey = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\OpenDAW'
$power = Join-Path $env:WINDIR 'System32/WindowsPowerShell/v1.0/powershell.exe'
$testScript = Join-Path $root 'update-windows.ps1'
$originalScript = Get-Content -LiteralPath "$repository/scripts/update-windows.ps1" -Raw
[IO.File]::WriteAllText($testScript,$originalScript.Replace($installedKey,$testKey))
Copy-Item -LiteralPath "$repository/scripts/update-windows-processes.ps1" -Destination $root
$originalLocalData = $env:LOCALAPPDATA
$originalSuffix = $env:OPENDAW_AI_PIPE_SUFFIX
$originalTemp = $env:TEMP
$originalTmp = $env:TMP
$unpack = Join-Path $env:TEMP ('OpenDAW NSIS QA ' + [Guid]::NewGuid().ToString('N').Substring(0,8))
New-Item -ItemType Directory -Path $unpack | Out-Null
$env:TEMP = Get-TestShortPath $unpack
$env:TMP = $env:TEMP
$env:LOCALAPPDATA = $profile
$env:OPENDAW_AI_PIPE_SUFFIX = 'update-qa-' + [Guid]::NewGuid().ToString('N')
$children = [Collections.Generic.List[Diagnostics.Process]]::new()

function Start-Child([string] $Executable, [string] $Arguments, [switch] $InputPipe) {
    $info = [Diagnostics.ProcessStartInfo]::new($Executable,$Arguments)
    $info.UseShellExecute = $false
    $info.CreateNoWindow = $true
    $info.RedirectStandardInput = $InputPipe
    $info.RedirectStandardOutput = $true
    $info.RedirectStandardError = $true
    return [Diagnostics.Process]::Start($info)
}

function Start-Mcp([string] $Directory, [switch] $ShortPath) {
    $executable = Join-Path $Directory 'OpenDAW-MCP-Server.exe'
    if ($ShortPath) {
        $alias = Get-TestShortPath $executable
        if ((Split-Path -Leaf $alias) -eq (Split-Path -Leaf $executable)) {
            throw 'The helper needs a real executable 8.3 alias for this test.'
        }
        $executable = $alias
    }
    $process = Start-Child $executable '' -InputPipe
    $children.Add($process)
    $process.StandardInput.WriteLine('{"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2025-11-25","capabilities":{},"clientInfo":{"name":"Update QA","version":"1"}}}')
    $process.StandardInput.Flush()
    $reply = $process.StandardOutput.ReadLineAsync()
    if (!$reply.Wait(5000) -or ($reply.Result | ConvertFrom-Json).result.serverInfo.name -ne 'OpenDAW-MCP-Server') {
        throw 'MCP helper did not initialize.'
    }
    return $process
}

function Start-Update([string] $Options) {
    return Start-Child $power ('-NoProfile -NonInteractive -ExecutionPolicy Bypass -File "{0}" -Payload "{1}" -FromVersion {2} -ToVersion 1.0.1 {3}' -f $testScript,(Get-TestShortPath $payload),$fromVersion,$Options)
}

function Start-Installer([bool] $Consent) {
    $args = if ($Consent) { "/S /CLOSEOPENDAW /D=$fixture" } else { "/S /D=$fixture" }
    return Start-Child $Installer $args
}

function Finish-Update($Process, [bool] $Success, [string] $Expected, [switch] $UseInstallerLog) {
    try {
        $stdout = $Process.StandardOutput.ReadToEndAsync()
        $stderr = $Process.StandardError.ReadToEndAsync()
        if (!$Process.WaitForExit(60000)) { $Process.Kill(); throw 'The update test timed out.' }
        $output = $stdout.Result + $stderr.Result
        if ($UseInstallerLog) {
            # nsExec sends child output to the installer window, not stdout.
            $latest = Get-ChildItem -LiteralPath (Join-Path $profile 'OpenDAW\Updates') -Filter 'update-*.log' |
                      Sort-Object Name -Descending | Select-Object -First 1
            $output += Get-Content -LiteralPath $latest.FullName -Raw
            $entry = [regex]::Match($output,'(?m)Extracted package: ([^\r\n]+)')
            $unpacked = $entry.Groups[1].Value
            if (!$entry.Success -or $unpacked -notmatch '~\d+' -or $unpacked -notmatch '\\ns[a-z]*[0-9a-f]+\.tmp\\payload$') {
                throw "The generated NSIS updater did not exercise a short temporary payload path: $unpacked"
            }
        }
        $output | Write-Output
        if (($Process.ExitCode -eq 0) -ne $Success -or $output -notmatch $Expected) {
            throw "Unexpected updater status $($Process.ExitCode)."
        }
    } finally { $Process.Dispose() }
}

function Assert-IdenticalPayload {
    if ((Get-FileHash -LiteralPath (Join-Path $fixture 'SHA256SUMS.txt')).Hash -ne
        (Get-FileHash -LiteralPath (Join-Path $payload 'SHA256SUMS.txt')).Hash) {
        throw 'Installed checksum manifest differs from the payload.'
    }
    foreach ($line in Get-Content -LiteralPath (Join-Path $payload 'SHA256SUMS.txt') -Encoding UTF8) {
        $expected, $entry = $line -split '  ',2
        $actual = (Get-FileHash -LiteralPath (Join-Path $fixture $entry)).Hash
        if ($actual -ne $expected) { throw "Installed package file differs: $entry" }
    }
    if ((Get-Content -LiteralPath (Join-Path $fixture 'BUILD_INFO.json') -Raw | ConvertFrom-Json).productVersion -ne '1.0.1' -or
        (Get-Item -LiteralPath (Join-Path $fixture 'OpenDAW.exe')).VersionInfo.ProductVersion -ne '1.0.1') {
        throw 'The updated installation does not identify itself as 1.0.1.'
    }
}

try {
    New-Item -Path $testKey | Out-Null
    Set-ItemProperty -LiteralPath $testKey -Name InstallLocation -Value $fixture
    Set-ItemProperty -LiteralPath $testKey -Name DisplayVersion -Value $fromVersion
    if ($Installer) {
        $registered = Get-ItemProperty -LiteralPath $installedKey
        $registeredHash = (Get-FileHash -LiteralPath (Join-Path $registered.InstallLocation 'OpenDAW.exe')).Hash
    }
    $userFile = Join-Path $fixture 'local-user.keep'
    Set-Content -LiteralPath $userFile -Value 'private test data' -Encoding ascii
    $oldInfo = (Get-FileHash -LiteralPath (Join-Path $fixture BUILD_INFO.json)).Hash
    $lockedFile = [IO.File]::Open((Join-Path $fixture 'RELEASE_NOTES.md'),'Open','Read','Read')
    try {
        if ($Installer) {
            Finish-Update (Start-Installer $true) $false "Rolled back to $fromVersion" -UseInstallerLog
        } else {
            Finish-Update (Start-Update '-Consent') $false "Rolled back to $fromVersion"
        }
    }
    finally { $lockedFile.Dispose() }
    if ((Get-FileHash -LiteralPath (Join-Path $fixture BUILD_INFO.json)).Hash -ne $oldInfo -or
        (Test-Path -LiteralPath (Join-Path $fixture '.opendaw-update'))) { throw 'Rollback did not restore the previous installation.' }
    'PASS failed file replacement rolls back and releases the restart barrier'
    $legacy = Join-Path $fixture 'OpenDAW-MCP-Server.exe'
    $sameName = Start-Mcp $payload
    $first = Start-Mcp $fixture
    if ($Installer) {
        Finish-Update (Start-Installer $false) $false 'explicitly pass /CLOSEOPENDAW' -UseInstallerLog
    } else {
        Finish-Update (Start-Update '') $false 'explicitly pass /CLOSEOPENDAW'
    }
    if ($first.HasExited -or (Test-Path -LiteralPath (Join-Path $fixture '.opendaw-update'))) {
        throw 'An unconfirmed update changed the running installation.'
    }
    $second = Start-Mcp $fixture -ShortPath
    $update = if ($Installer) { Start-Installer $true } else { Start-Update '-Consent' }
    $probeDeadline = [Diagnostics.Stopwatch]::StartNew()
    $restartBlocked = $false
    try {
        while (!$update.HasExited -and $probeDeadline.Elapsed.TotalSeconds -lt 12) {
            if (Test-Path -LiteralPath (Join-Path $fixture '.opendaw-update')) {
                try {
                    $probe = Start-Child $legacy '--version'
                    try { if (!$probe.WaitForExit(3000)) { $probe.Kill() } }
                    finally { $probe.Dispose() }
                } catch {
                    if ($_.Exception.GetBaseException().NativeErrorCode -eq 5) { $restartBlocked = $true; break }
                    throw
                }
            }
            Start-Sleep -Milliseconds 100
        }
    } finally { Finish-Update $update $true 'OpenDAW updated to 1.0.1' -UseInstallerLog:([bool]$Installer) }
    if (!$restartBlocked -or !$first.HasExited -or !$second.HasExited -or $sameName.HasExited) {
        throw 'Restart inhibition, exact installation matching or legacy MCP shutdown failed.'
    }
    if ((Get-Content -LiteralPath $userFile) -ne 'private test data') { throw 'A user file changed.' }
    Assert-IdenticalPayload
    'PASS consent refusal, two live legacy MCP sessions, restart barrier and unrelated installation'
    if ($Installer) {
        $after = Get-ItemProperty -LiteralPath $installedKey
        if ($registered.DisplayVersion -ne $after.DisplayVersion -or $registered.InstallLocation -ne $after.InstallLocation -or
            $registeredHash -ne (Get-FileHash -LiteralPath (Join-Path $after.InstallLocation 'OpenDAW.exe')).Hash -or
            (Get-ItemProperty -LiteralPath $testKey).DisplayVersion -ne $fromVersion) {
            throw 'The explicit updater target affected an installation registration.'
        }
        'PASS generated NSIS updater with real 8.3 extraction path and all installed file hashes verified'
        Set-ItemProperty -LiteralPath $testKey -Name DisplayVersion -Value '1.0.1'
    }

    $current = Start-Mcp $fixture
    Add-Content -LiteralPath (Join-Path $fixture 'RELEASE_NOTES.md') -Value 'damaged package file'
    $repair = '-SetupRoot "' + $fixture + '" -Consent'
    Finish-Update (Start-Update $repair) $true 'OpenDAW updated to 1.0.1'
    if (!$current.HasExited -or $current.ExitCode -ne 0) { throw 'The current MCP server did not disconnect cooperatively.' }
    if ((Get-FileHash -LiteralPath (Join-Path $fixture 'RELEASE_NOTES.md')).Hash -ne
        (Get-FileHash -LiteralPath (Join-Path $payload 'RELEASE_NOTES.md')).Hash) { throw 'Repair did not restore the damaged package file.' }
    $restarted = Start-Mcp $fixture
    if ($restarted.HasExited) { throw 'MCP failed to restart after the update.' }
    'PASS repair of installed 1.0.1, graceful MCP disconnect and restart'
}
finally {
    foreach ($process in $children) {
        if (!$process.HasExited) {
            $process.StandardInput.Close()
            if (!$process.WaitForExit(5000)) { $process.Kill() }
        }
        $process.Dispose()
    }
    if (Test-Path -LiteralPath $testKey) { Remove-Item -LiteralPath $testKey }
    $env:LOCALAPPDATA = $originalLocalData
    $env:OPENDAW_AI_PIPE_SUFFIX = $originalSuffix
    $env:TEMP = $originalTemp
    $env:TMP = $originalTmp
}
