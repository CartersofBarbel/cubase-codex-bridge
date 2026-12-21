# Sets the only approved project folder. This script does not copy or edit a project.
[CmdletBinding(DefaultParameterSetName='Enable')]
param(
    [Parameter(Mandatory=$true,ParameterSetName='Enable')][string]$ProjectCopy,
    [Parameter(Mandatory=$true,ParameterSetName='Disable')][switch]$ReadOnly
)
$ErrorActionPreference='Stop'
$mod=Join-Path $env:APPDATA 'Cubays\mods\cubays_bridge'
$settings=Join-Path $env:APPDATA 'Cubays\settings'
$dir=Join-Path $settings 'cubays_bridge'
$policy=Join-Path $dir 'write-target.txt'
$old=Join-Path $mod 'write-target.txt'
if(!(Test-Path -LiteralPath "$mod\mod.json" -PathType Leaf)){throw 'Install Cubase Bridge first.'}
$manifest=Get-Content -LiteralPath "$mod\mod.json" -Raw -Encoding UTF8 | ConvertFrom-Json
if($manifest.id -ne 'cubays_bridge' -or [version]$manifest.version -lt [version]'2.3.0'){throw 'This script needs Cubase Bridge 2.3 or later.'}
foreach($path in @($mod,$settings,$dir,$policy,$old)){
    if((Test-Path -LiteralPath $path) -and (Get-Item -LiteralPath $path -Force).Attributes -band [IO.FileAttributes]::ReparsePoint){throw 'Linked policy path.'}
}
$target=''
if(!$ReadOnly){
    $f=Get-Item -LiteralPath $ProjectCopy -Force
    if($f.PSIsContainer -or $f.Extension -ne '.cpr' -or $f.FullName -notmatch '^[A-Za-z]:\\'){throw 'Choose a local .cpr COPY in its own folder.'}
    $node=$f
    while($node){
        if($node.Attributes -band [IO.FileAttributes]::ReparsePoint){throw 'Symlinks and junctions are not supported.'}
        if($node -is [IO.DirectoryInfo]){$node=$node.Parent}else{$node=$node.Directory}
    }
    $files=@(Get-ChildItem -LiteralPath $f.DirectoryName -Force | Where-Object {$_.Extension -in @('.bak','.cpr','.npr')})
    if($files.Count -ne 1){throw 'Keep one project copy in its own folder. Check for .bak and .npr files.'}
    $target=$f.FullName
}
[IO.Directory]::CreateDirectory($dir)|Out-Null
# Retire any older grant when the user changes or revokes the scope.
if(Test-Path -LiteralPath $old -PathType Leaf){
    Move-Item -LiteralPath $old -Destination ($old+'.retired-'+[Guid]::NewGuid().ToString('N'))
}
$stage=$policy+'.'+[Guid]::NewGuid().ToString('N')
[IO.File]::WriteAllText($stage,$target,[Text.UTF8Encoding]::new($false))
if([IO.File]::Exists($policy)){
    [IO.File]::Replace($stage,$policy,[System.Management.Automation.Language.NullString]::Value)
}else{[IO.File]::Move($stage,$policy)}
if($ReadOnly){Write-Output 'Read-only mode.'}else{Write-Output "Enabled only in: $target. Check cubase_status in the active project."}
