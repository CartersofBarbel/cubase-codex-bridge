# Windows x64, MSVC Developer PowerShell, CMake, Ninja and Python.
# Builds and validates the SDK package only. No install, publish or project access.
[CmdletBinding()]
param([string]$BuildRoot=(Join-Path $PSScriptRoot 'build'),[string]$CubaysRoot='')
$ErrorActionPreference='Stop'
function Invoke-BridgeCommand {
    param([string]$Exe,[string[]]$Arguments)
    & $Exe @Arguments
    if($LASTEXITCODE -ne 0){throw "$Exe failed with code $LASTEXITCODE"}
}
$module=Join-Path $PSScriptRoot 'cubays-timeline'
$meta=Get-Content -Raw -Encoding UTF8 -LiteralPath "$module\mod.json" | ConvertFrom-Json
$dist=Join-Path $BuildRoot 'dist'
$bundle=Join-Path $BuildRoot 'release'
$configure=@('-S',$module,'-B',$BuildRoot,'-G','Ninja','-DBRIDGE_CLASSIC=OFF','-DCMAKE_BUILD_TYPE=RelWithDebInfo',"-DCUBAYS_MODS_DIST=$dist")
if(!$CubaysRoot){$CubaysRoot=Join-Path $module 'cubays-sdk'}
$configure+="-DCUBAYS_ROOT=$CubaysRoot"
Invoke-BridgeCommand cmake $configure
Invoke-BridgeCommand cmake @('--build',$BuildRoot)
$python=@('-I','-B','-X','utf8')
Invoke-BridgeCommand python ($python+@("$module\tests\test_pipe.py","$BuildRoot\bridge-test.exe","$dist\$($meta.id)\$($meta.dll)"))
foreach($file in @('test_events.py','test_timeline.py','test_cunductor.py')){
    Invoke-BridgeCommand python ($python+@("$module\tests\$file"))
}
Invoke-BridgeCommand python ($python+@("$PSScriptRoot\packaging\package.py","$dist\$($meta.id)-$($meta.version).zip",$bundle))
Invoke-BridgeCommand python ($python+@("$module\tests\test_contract.py",$bundle))
Write-Output "Verified SDK release: $bundle"
