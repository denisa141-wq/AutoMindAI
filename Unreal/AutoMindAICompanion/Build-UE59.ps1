[CmdletBinding()]
param(
    [string] $EngineRoot = $env:UE_ROOT,
    [string] $PackageDirectory = (Join-Path $PSScriptRoot "BuildOutput\UE59-Win64"),
    [ValidateSet("Win64")]
    [string] $TargetPlatform = "Win64"
)

$ErrorActionPreference = "Stop"
if ([string]::IsNullOrWhiteSpace($EngineRoot)) {
    $EngineRoot = "C:\Program Files\Epic Games\UE_5.9"
}

$genericBuild = Join-Path $PSScriptRoot "Build-UE.ps1"
if (-not (Test-Path -LiteralPath $genericBuild -PathType Leaf)) {
    throw "Generic Unreal build script not found: $genericBuild"
}

& $genericBuild -EngineRoot $EngineRoot -PackageDirectory $PackageDirectory -TargetPlatform $TargetPlatform -RequiredVersion "5.9"
if ($LASTEXITCODE -ne 0) {
    throw "UE 5.9 compatibility wrapper failed with exit code $LASTEXITCODE"
}
