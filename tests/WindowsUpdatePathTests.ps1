$ErrorActionPreference = 'Stop'
. "$PSScriptRoot/WindowsUpdatePathHelpers.ps1"

$tokens = $null
$errors = $null
$source = Join-Path (Split-Path -Parent $PSScriptRoot) 'scripts/update-windows.ps1'
$syntax = [Management.Automation.Language.Parser]::ParseFile($source,[ref]$tokens,[ref]$errors)
if ($errors.Count) { throw $errors[0] }
$names = @('Get-CanonicalUpdatePath','Assert-NoUpdateReparsePoint','Resolve-PayloadPath','Read-PayloadManifest')
foreach ($definition in $syntax.FindAll({param($node)
    $node -is [Management.Automation.Language.FunctionDefinitionAst] -and $node.Name -in $names
},$false)) {
    Invoke-Expression $definition.Extent.Text
}

function Assert-Rejected([scriptblock] $Run,[string] $Expected) {
    try { & $Run | Out-Null }
    catch {
        if ($_.Exception.Message -like "*$Expected*") { return }
        throw
    }
    throw "Accepted an invalid path or manifest ($Expected)."
}

$sandbox = Join-Path $env:TEMP ('OpenDAW Path QA ' + [Guid]::NewGuid().ToString('N').Substring(0,8))
$base = Join-Path $sandbox 'payload'
$outside = Join-Path $sandbox 'payload-neighbor'
$unicode = ([string][char]0x00dc) + '-' + [char]0x97f3
$relative = "$unicode/nested.txt"
New-Item -ItemType Directory -Force -Path (Join-Path $base $unicode),$outside | Out-Null
$short = Get-TestShortPath $base
if ($short -eq $base) { throw 'The test volume must expose an actual 8.3 path alias.' }

$entries = @('BUILD_INFO.json','OpenDAW.exe','OpenDAW-MCP-Server.exe',$relative)
foreach ($entry in $entries) {
    [IO.File]::WriteAllText((Join-Path $base $entry),'path regression fixture')
}
$manifest = Join-Path $base 'SHA256SUMS.txt'
$valid = @(foreach ($entry in $entries) {
    '{0}  {1}' -f (Get-FileHash -LiteralPath (Join-Path $base $entry)).Hash.ToLowerInvariant(),$entry
})
[IO.File]::WriteAllLines($manifest,$valid)
foreach ($root in $base,$short,($short.ToLowerInvariant()+'\'),($base.Replace('\','/')+'/')) {
    foreach ($entry in $entries) {
        $actual = Resolve-PayloadPath $root $entry
        $expected = Join-Path $base ($entry.Replace('/','\'))
        if (![string]::Equals($actual,$expected,[StringComparison]::OrdinalIgnoreCase)) { throw "Unexpected path: $actual" }
    }
    if ((Read-PayloadManifest $root $true).Count -ne $entries.Count) { throw 'Manifest count changed.' }
}
$future = Join-Path $short 'new branch/deeper'
if ((Resolve-PayloadPath $future 'pending/info.json') -ne (Join-Path $base 'new branch\deeper\pending\info.json')) {
    throw 'An as-yet nonexistent staging directory was normalized incorrectly.'
}
'PASS long and 8.3 paths, case, trailing separators, BUILD_INFO.json and nested Unicode entry'

foreach ($entry in '../payload-neighbor/secret','nested/../secret','nested/./secret','../payload/foo',
    'C:/Windows/win.ini','C:win.ini','\\server\share\file','\\?\C:\Windows','\absolute','/absolute',
    'nested//file','nested/file:stream','NUL.txt','COM1 .dat','name./data','name /data') {
    Assert-Rejected { Resolve-PayloadPath $short $entry } 'Invalid package path'
}
foreach ($root in 'C:relative','\not-fully-qualified','\\?\C:\Windows') {
    Assert-Rejected { Resolve-PayloadPath $root 'BUILD_INFO.json' } 'Expected an absolute Windows path'
}
$fileAlias = Split-Path -Leaf (Get-TestShortPath (Join-Path $base 'BUILD_INFO.json'))
if ($fileAlias -eq 'BUILD_INFO.json') { throw 'The fixture needs an 8.3 file alias.' }
Assert-Rejected { Resolve-PayloadPath $base $fileAlias } 'Noncanonical package entry'
foreach ($line in @($valid[0].Replace('BUILD_INFO.json','build_info.json') , ('0'*64 + '  ../escape'))) {
    [IO.File]::WriteAllLines($manifest,($valid + $line))
    $reason = if ($line.EndsWith('/escape')) { 'Invalid package path' } else { 'Duplicate package file' }
    Assert-Rejected { Read-PayloadManifest $short $false } $reason
}
[IO.File]::WriteAllLines($manifest,$valid)
[IO.File]::AppendAllText((Join-Path $base 'BUILD_INFO.json'),'tampered')
Assert-Rejected { Read-PayloadManifest $short $true } 'Package checksum mismatch: BUILD_INFO.json'
'PASS traversal, absolute entries, reserved devices, manifest aliases, duplicates and damaged checksums'

$junction = Join-Path $base 'redirect'
New-Item -ItemType Junction -Path $junction -Target $outside | Out-Null
Assert-Rejected { Resolve-PayloadPath $short 'redirect/escape.txt' } 'Reparse point'
Assert-Rejected { Resolve-PayloadPath (Join-Path $junction 'child') 'escape.txt' } 'Reparse point'
$junctionAtBase = Join-Path $sandbox 'base redirect'
New-Item -ItemType Junction -Path $junctionAtBase -Target $base | Out-Null
Assert-Rejected { Resolve-PayloadPath $junctionAtBase 'BUILD_INFO.json' } 'Reparse point'
'PASS junction at target, base and ancestor'

$link = Join-Path $base 'symbolic.txt'
$missing = Join-Path $outside 'missing.txt'
if ([OpenDAWTestPaths]::CreateSymbolicLink($link,$missing,2)) {
    Assert-Rejected { Resolve-PayloadPath $short 'symbolic.txt' } 'Reparse point'
    'PASS dangling symbolic link'
} else {
    $code = [Runtime.InteropServices.Marshal]::GetLastWin32Error()
    if ($code -ne 1314) { throw [ComponentModel.Win32Exception]::new($code) }
    'SKIP physical symbolic link: Windows token lacks symbolic link creation privilege'
}
