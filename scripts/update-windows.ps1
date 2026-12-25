param(
    [Parameter(Mandatory)] [string] $Payload,
    [Parameter(Mandatory)] [string] $FromVersion,
    [Parameter(Mandatory)] [string] $ToVersion,
    [string] $SetupRoot,
    [string] $TargetRoot,
    [string] $Uninstaller,
    [string] $ErrorFile,
    [switch] $Interactive,
    [switch] $Consent
)
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot/update-windows-processes.ps1"
$logDirectory = Join-Path $env:LOCALAPPDATA 'OpenDAW\Updates'
New-Item -ItemType Directory -Force -Path $logDirectory | Out-Null
$logFile = Join-Path $logDirectory ("update-{0}.log" -f (Get-Date -Format 'yyyyMMdd-HHmmss-fff'))
$registry = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\OpenDAW'

function Write-UpdateLog([string] $Message) {
    Add-Content -LiteralPath $logFile -Value "$(Get-Date -Format o) $Message" -Encoding UTF8
    Write-Output $Message
}

function Get-CanonicalUpdatePath([string] $Path) {
    if ($Path -notmatch '^(?:[a-zA-Z]:[\\/]|\\\\[^\\/?:.][^\\/?:]*[\\/][^\\/?:]+(?:[\\/]|$))') {
        throw "Expected an absolute Windows path: $Path"
    }
    # Windows PowerShell expands existing 8.3 components in GetFullPath.
    # Use the same representation for the root and every candidate.
    $full = [IO.Path]::GetFullPath($Path.Replace('/','\'))
    $volume = [IO.Path]::GetPathRoot($full)
    if ($full.Length -gt $volume.Length) { return $full.TrimEnd('\') }
    return $volume
}

function Assert-NoUpdateReparsePoint([string] $Path) {
    try { $attributes = [IO.File]::GetAttributes($Path) }
    catch [IO.FileNotFoundException], [IO.DirectoryNotFoundException] { return }
    if ($attributes -band [IO.FileAttributes]::ReparsePoint) { throw "Reparse point: $Path" }
}

function Resolve-PayloadPath([string] $Base, [string] $RelativePath) {
    $segments = $RelativePath.Split('/')
    if ($RelativePath -notmatch '^[^:/\\]+(?:/[^:/\\]+)*$' -or
        ($segments | Where-Object {
            $_ -match '[<>"|?*\x00-\x1f]|[. ]$' -or
            $_ -match '^(?:CON|PRN|AUX|NUL|CONIN\$|CONOUT\$|(?:COM|LPT)[1-9\u00b9\u00b2\u00b3]) *(?:\.|$)'
        })) {
        throw "Invalid package path: $RelativePath"
    }
    $current = Get-CanonicalUpdatePath $Base
    $prefix = $current.TrimEnd('\') + '\'
    $ancestors = [Collections.Generic.Stack[string]]::new()
    $ancestors.Push($current)
    $parent = [IO.Directory]::GetParent($current)
    while ($null -ne $parent) {
        $ancestors.Push($parent.FullName)
        $parent = $parent.Parent
    }
    foreach ($ancestor in $ancestors) { Assert-NoUpdateReparsePoint $ancestor }

    foreach ($segment in $segments) {
        $joined = [IO.Path]::Combine($current,$segment)
        $current = Get-CanonicalUpdatePath $joined
        if (!$current.StartsWith($prefix,[StringComparison]::OrdinalIgnoreCase)) {
            throw "Package path escapes root: $RelativePath"
        }
        # A manifest entry must identify the same filename in the extracted
        # payload and at the destination, where 8.3 alias allocation can differ.
        if (![string]::Equals($current,$joined,[StringComparison]::OrdinalIgnoreCase)) {
            throw "Noncanonical package entry: $RelativePath"
        }
        Assert-NoUpdateReparsePoint $current
    }
    return $current
}

function Read-PayloadManifest([string] $Base, [bool] $Verify) {
    $files = @{}
    foreach ($line in Get-Content -LiteralPath (Resolve-PayloadPath $Base 'SHA256SUMS.txt') -Encoding UTF8) {
        if ($line -notmatch '^([a-f0-9]{64})  (.+)$') { throw 'Invalid package checksum manifest' }
        $digest = $Matches[1]
        $entry = $Matches[2]
        if ($files.ContainsKey($entry)) { throw "Duplicate package file: $entry" }
        $file = Resolve-PayloadPath $Base $entry
        if ($Verify -and (Get-FileHash -LiteralPath $file -Algorithm SHA256).Hash -ne $digest) {
            throw "Package checksum mismatch: $entry"
        }
        $files.Add($entry,$digest)
    }
    foreach ($name in 'OpenDAW.exe','OpenDAW-MCP-Server.exe','BUILD_INFO.json') {
        if (!$files.ContainsKey($name)) { throw "Missing required manifest entry: $name" }
    }
    return $files
}

function Restore-Update([string] $Base, [string] $Transaction, $Plan, [string] $Baseline) {
    foreach ($entry in $Plan) {
        $file = Resolve-PayloadPath $Base $entry.path
        $backup = Resolve-PayloadPath $Transaction ('backup/' + $entry.path)
        if (Test-Path -LiteralPath $backup -PathType Leaf) {
            if (Test-Path -LiteralPath $file) {
                $replaced = Resolve-PayloadPath $Transaction ('replaced/' + $entry.path)
                New-Item -ItemType Directory -Force -Path (Split-Path -Parent $replaced) | Out-Null
                [IO.File]::Replace($backup,$file,$replaced)
            }
            else { [IO.File]::Move($backup,$file) }
        }
        elseif (!$entry.existed -and (Test-Path -LiteralPath $file -PathType Leaf) -and
            (Get-FileHash -LiteralPath $file -Algorithm SHA256).Hash -eq $entry.digest) {
            Remove-Item -LiteralPath $file
        }
    }
    if ($registry) { Set-ItemProperty -LiteralPath $registry -Name DisplayVersion -Value $Baseline }
}

$lock = $null
$transaction = $null
$gate = $null
$clearGate = $false
$started = $false
try {
    if (!$([Environment]::Is64BitProcess) -or $env:PROCESSOR_ARCHITECTURE -ne 'AMD64') { throw 'Windows x64 is required.' }
    $installation = if (Test-Path -LiteralPath $registry) { Get-ItemProperty -LiteralPath $registry }
    if (!$TargetRoot -and !$installation.InstallLocation) {
        throw 'An installed OpenDAW x64 package is required.'
    }
    if ($TargetRoot -and $SetupRoot) { throw 'Specify a single installation directory.' }
    $root = Get-CanonicalUpdatePath $(if ($TargetRoot) { $TargetRoot } else { $installation.InstallLocation })
    if ($SetupRoot -and ![string]::Equals($root,(Get-CanonicalUpdatePath $SetupRoot),[StringComparison]::OrdinalIgnoreCase)) {
        throw 'Setup can only update the registered OpenDAW installation.'
    }
    if ($TargetRoot -and (!$installation.InstallLocation -or
        ![string]::Equals($root,(Get-CanonicalUpdatePath $installation.InstallLocation),[StringComparison]::OrdinalIgnoreCase))) {
        # An explicitly selected, separate copy has no registration to update.
        $registry = $null
    }
    if (!(Test-Path -LiteralPath $root -PathType Container)) { throw 'OpenDAW installation folder does not exist.' }
    $parent = Split-Path -Parent $root
    if (!$parent) { throw 'Select an OpenDAW installation directory below the drive root.' }
    $gate = Resolve-PayloadPath $root '.opendaw-update'
    $transactionName = '.' + (Split-Path -Leaf $root) + '.update'
    $transaction = Resolve-PayloadPath $parent $transactionName
    $lockFile = Resolve-PayloadPath $parent ($transactionName + '.lock')
    $lock = [IO.File]::Open($lockFile,[IO.FileMode]::OpenOrCreate,[IO.FileAccess]::Write,[IO.FileShare]::None)
    $knownOrigins = @($FromVersion.Split(','))
    if ($knownOrigins | Where-Object { $_ -notmatch '^\d+\.\d+\.\d+$' }) {
        throw 'Invalid list of supported source versions.'
    }
    if ($SetupRoot) { $knownOrigins += $ToVersion }

    Write-UpdateLog 'Verifying the update package and its checksums.'
    Write-UpdateLog "Extracted package: $Payload"
    $incoming = Get-Content -LiteralPath (Resolve-PayloadPath $Payload 'BUILD_INFO.json') -Raw -Encoding UTF8 | ConvertFrom-Json
    if ($incoming.productName -ne 'OpenDAW' -or $incoming.productVersion -ne $ToVersion -or $incoming.platform -ne 'Windows x64') {
        throw "The payload must be OpenDAW $ToVersion for Windows x64."
    }
    $newFiles = Read-PayloadManifest $Payload $true
    $planFile = Resolve-PayloadPath $transaction 'transaction.json'
    if (Test-Path -LiteralPath $planFile) {
        Write-UpdateLog 'Recovering the interrupted update.'
        $oldPlan = Get-Content -LiteralPath $planFile -Raw -Encoding UTF8 | ConvertFrom-Json
        if ($oldPlan.root -ne $root -or $knownOrigins -notcontains $oldPlan.from -or $oldPlan.to -ne $ToVersion) {
            throw "Unexpected update transaction at $transaction"
        }
        Assert-OpenDAWStopped $root
        Restore-Update $root $transaction $oldPlan.entries $oldPlan.from
        Set-OpenDAWLaunchPermissions $root $oldPlan.launchAcl $false
        if (Test-Path -LiteralPath $gate) { Remove-Item -LiteralPath $gate }
        Rename-Item -LiteralPath $transaction -NewName ($transactionName + '.recovered.' + [Guid]::NewGuid().ToString('N'))
    }
    if (Test-Path -LiteralPath $gate) { throw "Unrecognized update marker at $gate" }
    $current = Get-Content -LiteralPath (Resolve-PayloadPath $root 'BUILD_INFO.json') -Raw -Encoding UTF8 | ConvertFrom-Json
    $baseline = $current.productVersion
    if ($current.productName -ne 'OpenDAW' -or $knownOrigins -notcontains $baseline -or
        $current.platform -ne 'Windows x64' -or ($registry -and (Get-ItemProperty -LiteralPath $registry).DisplayVersion -ne $baseline)) {
        throw "This operation requires an installed OpenDAW Windows x64 version of $($knownOrigins -join ' or ')."
    }
    $oldFiles = Read-PayloadManifest $root $false
    $launchAcl = @(Read-OpenDAWLaunchPermissions $root)
    $repair = $SetupRoot -and $baseline -eq $ToVersion
    $modifiedImages = @(
    foreach ($record in $launchAcl) {
        $binary = $record.path
        if ((Get-FileHash -LiteralPath (Resolve-PayloadPath $root $binary) -Algorithm SHA256).Hash -ne $oldFiles[$binary]) {
            if (!$repair -or !$oldFiles.ContainsKey($binary)) {
                throw "Installed executable does not match the baseline manifest: $binary"
            }
            [IO.Path]::GetFileNameWithoutExtension($binary)
        }
    }
    )
    $newFiles['SHA256SUMS.txt'] = (Get-FileHash -LiteralPath (Resolve-PayloadPath $Payload 'SHA256SUMS.txt') -Algorithm SHA256).Hash
    $oldFiles['SHA256SUMS.txt'] = (Get-FileHash -LiteralPath (Resolve-PayloadPath $root 'SHA256SUMS.txt') -Algorithm SHA256).Hash
    $replaceUninstaller = $Uninstaller -and $registry
    if ($replaceUninstaller) {
        $uninstallerPath = Resolve-PayloadPath $root 'Uninstall.exe'
        if ($installation.UninstallString -ne ('"' + $uninstallerPath + '"')) {
            throw 'The registered uninstaller does not match the installation directory.'
        }
        $newFiles['Uninstall.exe'] = (Get-FileHash -LiteralPath $Uninstaller -Algorithm SHA256).Hash
        if (Test-Path -LiteralPath $uninstallerPath -PathType Leaf) {
            $oldFiles['Uninstall.exe'] = (Get-FileHash -LiteralPath $uninstallerPath -Algorithm SHA256).Hash
        }
    }
    if (Test-Path -LiteralPath $transaction) {
        Rename-Item -LiteralPath $transaction -NewName ($transactionName + '.staged.' + [Guid]::NewGuid().ToString('N'))
    }
    $plan = @(
        foreach ($entry in $newFiles.Keys | Sort-Object) {
            $destination = Resolve-PayloadPath $root $entry
            $exists = Test-Path -LiteralPath $destination -PathType Leaf
            if ($exists) {
                $hash = (Get-FileHash -LiteralPath $destination -Algorithm SHA256).Hash
                if ($hash -eq $newFiles[$entry]) { continue }
                if (!$oldFiles.ContainsKey($entry) -or (!$repair -and $hash -ne $oldFiles[$entry])) {
                    throw "Installed file was modified or is not owned by the package: $entry"
                }
            }
            [pscustomobject]@{path=$entry;existed=$exists;digest=$newFiles[$entry];removed=$false}
        }
        foreach ($entry in $oldFiles.Keys | Sort-Object) {
            if ($newFiles.ContainsKey($entry)) { continue }
            $file = Resolve-PayloadPath $root $entry
            if ((Test-Path -LiteralPath $file -PathType Leaf) -and
                (Get-FileHash -LiteralPath $file -Algorithm SHA256).Hash -eq $oldFiles[$entry]) {
                [pscustomobject]@{path=$entry;existed=$true;digest=$oldFiles[$entry];removed=$true}
            }
        }
    )
    Write-UpdateLog 'Searching for processes from this OpenDAW installation.'
    $images = @(Get-OpenDAWImages $root)
    try {
        $unverified = @($images | Where-Object Name -In $modifiedImages)
        if ($unverified.Count) { throw "$(Describe-OpenDAWImages $unverified): close the modified executable before repairing it." }
        Confirm-OpenDAWClosure $images $Interactive $Consent
    }
    finally { foreach ($image in $images) { $image.Dispose() } }
    $shutdownAuthorized = $Consent -or $images.Count -gt 0

    New-Item -ItemType Directory -Path $transaction | Out-Null
    foreach ($entry in $plan) {
        if ($entry.removed) { continue }
        $stage = Resolve-PayloadPath $transaction ('incoming/' + $entry.path)
        New-Item -ItemType Directory -Force -Path (Split-Path -Parent $stage) | Out-Null
        $source = if ($replaceUninstaller -and $entry.path -eq 'Uninstall.exe') { $Uninstaller }
            else { Resolve-PayloadPath $Payload $entry.path }
        Copy-Item -LiteralPath $source -Destination $stage
    }
    $pending = Resolve-PayloadPath $transaction 'transaction.pending'
    [IO.File]::WriteAllText($pending,([pscustomobject]@{root=$root;from=$baseline;to=$ToVersion;entries=$plan;launchAcl=$launchAcl} | ConvertTo-Json -Depth 5))
    [IO.File]::Move($pending,$planFile)
    $started = $true
    New-Item -ItemType Directory -Path $gate | Out-Null
    $clearGate = $true
    Set-OpenDAWLaunchPermissions $root $launchAcl $true
    Stop-OpenDAWImages $root $shutdownAuthorized $modifiedImages
    Assert-OpenDAWStopped $root
    Write-UpdateLog 'Backing up and replacing package files.'
    foreach ($entry in $plan) {
        $file = Resolve-PayloadPath $root $entry.path
        $backup = Resolve-PayloadPath $transaction ('backup/' + $entry.path)
        New-Item -ItemType Directory -Force -Path (Split-Path -Parent $backup) | Out-Null
        if ($entry.removed) { [IO.File]::Move($file,$backup); continue }
        $stage = Resolve-PayloadPath $transaction ('incoming/' + $entry.path)
        if ($entry.existed) { [IO.File]::Replace($stage,$file,$backup) }
        else {
            New-Item -ItemType Directory -Force -Path (Split-Path -Parent $file) | Out-Null
            [IO.File]::Move($stage,$file)
        }
    }
    Write-UpdateLog 'Verifying updated files and product version.'
    Read-PayloadManifest $root $true | Out-Null
    if ($replaceUninstaller -and
        (Get-FileHash -LiteralPath $uninstallerPath -Algorithm SHA256).Hash -ne $newFiles['Uninstall.exe']) {
        throw 'Updated uninstaller checksum mismatch.'
    }
    if ((Get-Item -LiteralPath (Resolve-PayloadPath $root 'OpenDAW.exe')).VersionInfo.ProductVersion -ne $ToVersion) {
        throw "The updated executable does not report version $ToVersion."
    }
    Set-OpenDAWLaunchPermissions $root $launchAcl $false
    if ($registry) { Set-ItemProperty -LiteralPath $registry -Name DisplayVersion -Value $ToVersion }
    Rename-Item -LiteralPath $transaction -NewName ($transactionName + '.backup.' + [Guid]::NewGuid().ToString('N'))
    $started = $false
    Write-UpdateLog "OpenDAW updated to $ToVersion."
}
catch {
    $message = $_.Exception.Message
    Write-UpdateLog $message
    if ($ErrorFile) {
        try { Set-Content -LiteralPath $ErrorFile -Value ($message -replace '[\r\n]+',' ') -Encoding Unicode }
        catch { Write-UpdateLog 'Could not write installer error details.' }
    }
    if ($started) {
        try {
            Restore-Update $root $transaction $plan $baseline
            Set-OpenDAWLaunchPermissions $root $launchAcl $false
            Rename-Item -LiteralPath $transaction -NewName ($transactionName + '.failed.' + [Guid]::NewGuid().ToString('N'))
            Write-UpdateLog "Rolled back to $baseline."
        }
        catch { $clearGate = $false; Write-UpdateLog "Rollback incomplete. Recovery files are in $transaction. $($_.Exception.Message)" }
    }
    exit 1
}
finally {
    if ($clearGate -and (Test-Path -LiteralPath $gate -PathType Container)) { Remove-Item -LiteralPath $gate }
    if ($null -ne $lock) { $lock.Dispose() }
}
