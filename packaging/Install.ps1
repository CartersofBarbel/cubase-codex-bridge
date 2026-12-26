# Cubase Bridge for Windows x64. No elevation, downloads or project edits.
[CmdletBinding(DefaultParameterSetName='Install')]
param(
    [Parameter(ParameterSetName='Install')][switch]$CheckOnly,
    [Parameter(ParameterSetName='Install')][switch]$MixerOnly,
    [Parameter(ParameterSetName='Restore',Mandatory=$true)][string]$Restore
)
$ErrorActionPreference='Stop'
$root=Join-Path $env:APPDATA 'Cubays'
$bakRoot=Join-Path $env:LOCALAPPDATA 'Cubays\BridgeBackups'
$mod='mods\cubays_bridge'
$dll='runtime\CubaysCore.dll'
$files=@('client\cunductor.py','client\local_events.py','client\return_midi.py','client\timeline.py','client\cubays_mcp.py','cubays_bridge.dll','README.md','README.en.md','CHANGELOG.md','CHANGELOG.zh-CN.md','mod.json')
$destinations=@($files | ForEach-Object {Join-Path $mod $_})
$package=Join-Path $PSScriptRoot 'cubays_bridge-2.6.0.zip'
$zipHash='__MOD_HASH__'
$legacy="$root\$mod\write-target.txt"
$policy="$root\settings\cubays_bridge\write-target.txt"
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
foreach($f in @($root,"$root\runtime","$root\$dll","$root\mods","$root\$mod","$root\$mod\client","$root\settings","$root\settings\cubays_bridge",$legacy,$policy,$bakRoot)){Assert-PlainLocation $f}
foreach($item in $destinations){Assert-PlainLocation (Join-Path $root $item)}
if(!(Test-Path -LiteralPath "$root\$dll" -PathType Leaf)){throw 'Install a Cubays build matching your Cubase version first.'}
if((Get-BridgeDigest $package) -ne $zipHash){throw 'Mod archive failed verification.'}
$core=(Get-Item -LiteralPath "$root\$dll").VersionInfo.ProductVersion
if(!$core){
    if((Get-BridgeDigest "$root\$dll") -notin @(
        '906352ED4FA73CE5CD39846BC694D995C9E9B18832514EB0C6E3A295F4186F68',
        'EDEC9F328FB9933E894286B538B8DD55A3520D5D4B859E0B99B0D79D5A5D2332',
        'C7F95E4E0F6B3BDC8B46C1DE28E00D4391265D1474EF96555A2BBE6674D45DD7',
        '5FCA36E7699331894B5B940495026328CD51BFD1FFA49F98F2D081AD99A866D4'
    )){throw 'Unrecognized legacy Cubays core. No files changed.'}
    $core='0.16.3'
}
if(!$Restore -and $core -notin @('0.16.3','1.0.0','1.2.0','1.2.1','1.3.0')){throw "Untested Cubays $core. No files changed."}
Write-Output "Cubays $core will stay in place. Check the host build in the compatibility table."
$m=$null
$meta="$root\$mod\mod.json"
if(Test-Path -LiteralPath $meta){
    $m=Get-Content -Raw -LiteralPath $meta -Encoding UTF8 | ConvertFrom-Json
    if($m.id -ne 'cubays_bridge' -or $m.version -notin @('1.0.0','2.0.0','2.1.0','2.2.0','2.2.1','2.3.0','2.4.0','2.4.1','2.5.0','2.5.1','2.6.0')){throw 'Unexpected bridge version.'}
}elseif(@($destinations | Where-Object {Test-Path -LiteralPath "$root\$_"}).Count){
    throw 'Unidentified files already exist in the bridge folder.'
}
if(!$Restore -and $core -eq '0.16.3' -and $m -and [version]$m.version -lt [version]'2.3.0'){
    Write-Warning 'Existing legacy bridge: the SDK package cannot run native timeline edits or manage playback.'
    if(!$CheckOnly -and !$MixerOnly){throw 'Keep your legacy installation for these features. To intentionally switch use -MixerOnly.'}
}
if($CheckOnly){Write-Output 'Cubays and mod archive checked. Nothing changed.';return}
if(Get-Process -Name 'Cubase*' -ErrorAction SilentlyContinue){throw 'Please exit Cubase first.'}
if($Restore){
    $backup=(Resolve-Path -LiteralPath $Restore).Path
    if([IO.Path]::GetDirectoryName($backup) -ne $bakRoot -or [IO.Path]::GetFileName($backup) -notmatch '^\d{8}-\d{9}$'){throw 'Expected a backup made by this installer.'}
    Assert-PlainLocation $backup
    $snapshot=Get-Content -LiteralPath "$backup\state.json" -Raw -Encoding UTF8 | ConvertFrom-Json
    if($snapshot.Count -ne $destinations.Count){throw 'Unsupported restoration state.'}
    for($n=0;$n -lt $destinations.Count;$n++){
        $rel=$destinations[$n]
        $entry=$snapshot[$n]
        if($entry.item -ne $rel -or (Get-BridgeDigest "$root\$rel") -ne $entry.new){throw "Changed after installation: $rel"}
        if($entry.old -and (Get-BridgeDigest "$backup\previous\$rel") -ne $entry.old){throw 'Backup checksum mismatch.'}
    }
    $archive="$backup\removed-$(Get-Date -Format yyyyMMdd-HHmmssfff)"
    $entryByPath=@{}
    foreach($e in $snapshot){$entryByPath[$e.item]=$e}
    [array]::Reverse($destinations)
    foreach($rel in $destinations){
        $file=Join-Path $root $rel
        $prev=Join-Path "$backup\previous" $rel
        if($entryByPath[$rel].old){Copy-BridgeChecked $prev $file}
        else{
            $to=Join-Path $archive $rel
            [IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($to))|Out-Null
            Move-Item -LiteralPath $file -Destination $to
        }
    }
    # A policy created by this upgrade should not outlive its rollback.
    # Leave any user-edited policy intact. An explicit revocation stays revoked.
    if((Test-Path -LiteralPath "$backup\migration.sha256") -and (Test-Path -LiteralPath $policy) -and
       (Get-BridgeDigest $policy) -eq (Get-Content -LiteralPath "$backup\migration.sha256" -Raw).Trim()){
        Move-Item -LiteralPath $policy -Destination "$backup\migrated-policy.txt"
    }
    Write-Output 'Previous files restored. The write target and all projects are unchanged.'
    return
}
$backup=Join-Path $bakRoot (Get-Date -Format yyyyMMdd-HHmmssfff)
if(Test-Path -LiteralPath $backup){throw 'Backup folder already exists.'}
[IO.Directory]::CreateDirectory($backup)|Out-Null
Expand-Archive -LiteralPath $package -DestinationPath "$backup\release\mods"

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
    # Only upgrade a pre-2.3 installation. Never read policy from a downloaded mod zip.
    if($m -and [version]$m.version -lt [version]'2.3.0' -and (Test-Path -LiteralPath $legacy -PathType Leaf) -and !(Test-Path -LiteralPath $policy)){
        if((Get-Item -LiteralPath $legacy).Length -gt 4096){throw 'Invalid legacy policy.'}
        [IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($policy))|Out-Null
        (Get-BridgeDigest $legacy) | Set-Content -LiteralPath "$backup\migration.sha256" -Encoding Ascii
        [IO.File]::Copy($legacy,$policy,$false)
        if((Get-BridgeDigest $policy) -ne (Get-BridgeDigest $legacy)){throw 'Policy migration failed.'}
        Write-Output 'Existing copy policy migrated to settings\cubays_bridge.'
    }
    foreach($rel in $destinations){
        $changed+=$rel
        Copy-BridgeChecked "$backup\release\$rel" "$root\$rel"
    }
}catch{
    if((Test-Path -LiteralPath "$backup\migration.sha256") -and (Test-Path -LiteralPath $policy) -and
       (Get-BridgeDigest $policy) -eq (Get-Content -LiteralPath "$backup\migration.sha256" -Raw).Trim()){
        Move-Item -LiteralPath $policy -Destination "$backup\incomplete-policy.txt"
    }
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
Write-Output 'Installed Cubase Bridge 2.6.0. New installations start read-only.'
Write-Output "Backup: $backup"
Write-Output "Restore with: .\Install.ps1 -Restore ""$backup"""
