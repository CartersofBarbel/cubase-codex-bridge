# Run on Windows with Cubase closed. All writes use a new disposable profile.
param([Parameter(Mandatory)][string]$Bundle,[Parameter(Mandatory)][string]$StockCore)
$ErrorActionPreference='Stop'
$pkg=(Resolve-Path -LiteralPath $Bundle).Path
$core=(Resolve-Path -LiteralPath $StockCore).Path
$temp=Join-Path ([IO.Path]::GetTempPath()) ('bridge-install-'+[guid]::NewGuid().ToString('N'))
$before=$env:APPDATA
$beforeLocal=$env:LOCALAPPDATA
try {
    $env:APPDATA="$temp\roaming"
    $env:LOCALAPPDATA="$temp\local"
    $root="$env:APPDATA\Cubays"
    $policy="$root\settings\cubays_bridge\write-target.txt"
    $mod="$root\mods\cubays_bridge"
    [IO.Directory]::CreateDirectory("$root\runtime")|Out-Null
    Copy-Item -LiteralPath $core -Destination "$root\runtime\CubaysCore.dll"
    & "$pkg\Install.ps1" -CheckOnly | Out-Null
    if(Test-Path -LiteralPath $mod){throw 'CheckOnly wrote mod files'}
    & "$pkg\Install.ps1" | Out-Null
    if(Test-Path -LiteralPath $policy){throw 'New install must be read-only'}
    $target="$temp\test project\copy.cpr"
    [IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($target))|Out-Null
    [IO.File]::WriteAllText($target,'fixture')
    & "$pkg\Set-WriteTarget.ps1" -ProjectCopy $target | Out-Null
    if([IO.File]::ReadAllText($policy) -ne $target){throw 'Wrong copy configured'}
    & "$pkg\Set-WriteTarget.ps1" -ReadOnly | Out-Null
    if([IO.File]::ReadAllText($policy)){throw 'Read-only failed'}
    $backup=(Get-ChildItem "$env:LOCALAPPDATA\Cubays\BridgeBackups" -Directory | Select-Object -First 1).FullName
    & "$pkg\Install.ps1" -Restore $backup | Out-Null
    if(Test-Path -LiteralPath "$mod\mod.json"){throw 'Restore left mod active'}
    if((Get-FileHash "$root\runtime\CubaysCore.dll").Hash -ne (Get-FileHash $core).Hash){throw 'Core changed'}
    "Install, scope, revoke and restore PASS (Cubays $((Get-Item $core).VersionInfo.ProductVersion))"
}finally{
    $env:APPDATA=$before
    $env:LOCALAPPDATA=$beforeLocal
}
