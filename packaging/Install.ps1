# Cubase Bridge for Windows x64. No elevation, downloads or project edits.
[CmdletBinding(DefaultParameterSetName='Install')]
param(
    [Parameter(ParameterSetName='Install')][switch]$CheckOnly,
    [Parameter(ParameterSetName='Restore',Mandatory=$true)][string]$Restore
)
$ErrorActionPreference='Stop'
$root=Join-Path $env:APPDATA 'Cubays'
$bakRoot=Join-Path $env:LOCALAPPDATA 'Cubays\BridgeBackups'
$mod='mods\cubays_bridge'
$dll='runtime\CubaysCore.dll'
$files=@('client\local_events.py','client\return_midi.py','client\timeline.py','client\cubays_mcp.py','cubays_bridge.dll','README.md','mod.json')
$destinations=@($dll)+@($files | ForEach-Object {Join-Path $mod $_})
$package=Join-Path $PSScriptRoot 'cubays_bridge-2.2.0.zip'
$runtime=Join-Path $PSScriptRoot 'CubaysCore.dll'
$releaseCore='__CORE_HASH__'
$zipHash='__MOD_HASH__'
$originalCore='906352ED4FA73CE5CD39846BC694D995C9E9B18832514EB0C6E3A295F4186F68'
$previousRelease='EDEC9F328FB9933E894286B538B8DD55A3520D5D4B859E0B99B0D79D5A5D2332'
$previousBuild='C7F95E4E0F6B3BDC8B46C1DE28E00D4391265D1474EF96555A2BBE6674D45DD7'
function Assert-PlainLocation([string]$Path) {
    if((Test-Path -LiteralPath $Path) -and ((Get-Item -LiteralPath $Path -Force).Attributes -band [IO.FileAttributes]::ReparsePoint)){
        throw "Refusing linked location $Path"
    }
}
function Get-BridgeDigest([string]$Path) {
    (Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash
}
function Copy-BridgeChecked([string]$From,[string]$To){
    Assert-PlainLocation $From
    Assert-PlainLocation $To
    [IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($To))|Out-Null
    [IO.File]::Copy($From,$To,$true)
    if((Get-BridgeDigest $From) -ne (Get-BridgeDigest $To)){throw "Verification failed for $To"}
}
foreach($f in @($root,"$root\runtime","$root\mods","$root\$mod","$root\$mod\client",$bakRoot)){Assert-PlainLocation $f}
foreach($item in $destinations){Assert-PlainLocation (Join-Path $root $item)}
if(!(Test-Path -LiteralPath "$root\$dll" -PathType Leaf)){throw 'Install Cubays 0.16.3 first.'}
if((Get-BridgeDigest $runtime) -ne $releaseCore -or (Get-BridgeDigest $package) -ne $zipHash){throw 'Release files failed verification.'}
$current=Get-BridgeDigest "$root\$dll"
if($current -notin @($originalCore,$previousBuild,$previousRelease,$releaseCore)){throw 'Runtime build not recognized. No files changed.'}
$meta="$root\$mod\mod.json"
if(Test-Path -LiteralPath $meta){
    $m=Get-Content -Raw -LiteralPath $meta -Encoding UTF8 | ConvertFrom-Json
    if($m.id -ne 'cubays_bridge' -or $m.version -notin @('1.0.0','2.0.0','2.1.0','2.2.0')){throw 'Unexpected bridge version.'}
}elseif(@($destinations | Select-Object -Skip 1 | Where-Object {Test-Path -LiteralPath "$root\$_"}).Count){
    throw 'Unidentified files already exist in the bridge folder.'
}
if($CheckOnly){Write-Output 'Cubays and both release files checked. Nothing changed.';return}
if(Get-Process -Name 'Cubase*' -ErrorAction SilentlyContinue){throw 'Please exit Cubase first.'}
if($Restore){
    $backup=(Resolve-Path -LiteralPath $Restore).Path
    if([IO.Path]::GetDirectoryName($backup) -ne $bakRoot -or [IO.Path]::GetFileName($backup) -notmatch '^\d{8}-\d{9}$'){throw 'Expected a backup made by this installer.'}
    Assert-PlainLocation $backup
    $snapshot=Get-Content -LiteralPath "$backup\state.json" -Raw -Encoding UTF8 | ConvertFrom-Json
    if($snapshot.Count -ne $destinations.Count -or $current -ne $releaseCore){throw 'Unsupported restoration state.'}
    for($n=0;$n -lt $destinations.Count;$n++){
        $rel=$destinations[$n]
        $entry=$snapshot[$n]
        if($entry.item -ne $rel -or (Get-BridgeDigest "$root\$rel") -ne $entry.new){throw "Changed after installation: $rel"}
        if($entry.old -and (Get-BridgeDigest "$backup\previous\$rel") -ne $entry.old){throw 'Backup checksum mismatch.'}
    }
    $archive="$backup\removed-$(Get-Date -Format yyyyMMdd-HHmmssfff)"
    [array]::Reverse($destinations)
    foreach($rel in $destinations){
        $file=Join-Path $root $rel
        $prev=Join-Path "$backup\previous" $rel
        if(Test-Path -LiteralPath $prev){Copy-BridgeChecked $prev $file}
        else{
            $to=Join-Path $archive $rel
            [IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($to))|Out-Null
            Move-Item -LiteralPath $file -Destination $to
        }
    }
    Write-Output 'Previous files restored. The write target and all projects are unchanged.'
    return
}
$backup=Join-Path $bakRoot (Get-Date -Format yyyyMMdd-HHmmssfff)
if(Test-Path -LiteralPath $backup){throw 'Backup folder already exists.'}
[IO.Directory]::CreateDirectory($backup)|Out-Null
Expand-Archive -LiteralPath $package -DestinationPath "$backup\release\mods"
Copy-BridgeChecked $runtime "$backup\release\$dll"
$snapshot=@(foreach($rel in $destinations){
    $before=Join-Path $root $rel
    $after=Join-Path "$backup\release" $rel
    $old=$null
    if(Test-Path -LiteralPath $before){
        $old=Get-BridgeDigest $before
        Copy-BridgeChecked $before "$backup\previous\$rel"
    }
    [PSCustomObject]@{item=$rel; old=$old; new=Get-BridgeDigest $after}
})
$snapshot | ConvertTo-Json | Set-Content -LiteralPath "$backup\state.json" -Encoding UTF8
$changed=@()
try{
    foreach($rel in $destinations){
        $changed+=$rel
        Copy-BridgeChecked "$backup\release\$rel" "$root\$rel"
    }
}catch{
    foreach($rel in $changed){
        if(Test-Path -LiteralPath "$backup\previous\$rel"){Copy-BridgeChecked "$backup\previous\$rel" "$root\$rel"}
        elseif(Test-Path -LiteralPath "$root\$rel"){
            $to=Join-Path "$backup\incomplete" $rel
            [IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($to))|Out-Null
            Move-Item -LiteralPath "$root\$rel" -Destination $to
        }
    }
    throw
}
Write-Output 'Installed Cubase Bridge 2.2.0. New installations start read-only.'
Write-Output "Backup: $backup"
Write-Output "Restore with: .\Install.ps1 -Restore ""$backup"""
