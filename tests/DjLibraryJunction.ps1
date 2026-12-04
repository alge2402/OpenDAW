param([Parameter(Mandatory=$true)][string]$Executable,[Parameter(Mandatory=$true)][string]$Directory)
$ErrorActionPreference='Stop'
$projectRoot=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..'))
$allowed=[IO.Path]::GetFullPath((Join-Path $projectRoot 'out'))+[IO.Path]::DirectorySeparatorChar
$target=[IO.Path]::GetFullPath($Directory)
if(-not $target.StartsWith($allowed,[StringComparison]::OrdinalIgnoreCase) -or (Split-Path -Leaf $target) -ne 'dj3c-lib_reparse'){throw 'Junction fixtures must stay in the named QA output directory.'}
$collection=Join-Path $target 'collection';$outside=Join-Path $target 'outside'
New-Item -ItemType Directory -Path $collection,$outside -Force | Out-Null
foreach($pair in @(@('link-out',$outside),@('link-loop',$collection))){
    $link=Join-Path $collection $pair[0]
    if(Test-Path -LiteralPath $link){$item=Get-Item -LiteralPath $link;if($item.LinkType -ne 'Junction' -or [IO.Path]::GetFullPath([string]$item.Target) -ne [IO.Path]::GetFullPath($pair[1])){throw 'Unrecognized existing QA junction.'}}
    else {New-Item -ItemType Junction -Path $link -Target $pair[1] | Out-Null}
}
& $Executable lib_reparse $target
exit $LASTEXITCODE
