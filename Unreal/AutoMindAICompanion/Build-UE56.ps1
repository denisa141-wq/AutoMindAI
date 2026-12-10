[CmdletBinding()]
param(
    [string] $EngineRoot = $env:UE_ROOT,
    [string] $PackageDirectory = (Join-Path $PSScriptRoot "BuildOutput\UE56-Win64"),
    [ValidateSet("Win64")]
    [string] $TargetPlatform = "Win64"
)

$ErrorActionPreference = "Stop"

$pluginDescriptor = Join-Path $PSScriptRoot "AutoMindAICompanion.uplugin"
if (-not (Test-Path -LiteralPath $pluginDescriptor -PathType Leaf)) {
    throw "Plugin descriptor not found: $pluginDescriptor"
}

if ([string]::IsNullOrWhiteSpace($EngineRoot)) {
    $EngineRoot = "C:\Program Files\Epic Games\UE_5.6"
}

$runUat = Join-Path $EngineRoot "Engine\Build\BatchFiles\RunUAT.bat"
if (-not (Test-Path -LiteralPath $editor -PathType Leaf)) {
    throw "UnrealEditor.exe was not found: $editor"
}
$engineVersion = (& $editor -version 2>&1 | Out-String)
if ($LASTEXITCODE -ne 0 -or $engineVersion -notmatch "5\\.6") {
    throw "The selected engine must be Unreal Engine 5.6. Detected: $engineVersion"
}

if (-not (Test-Path -LiteralPath $editor -PathType Leaf)) {
    throw "UnrealEditor.exe was not found: $editor"
}
$engineVersion = (& $editor -version 2>&1 | Out-String)
if ($LASTEXITCODE -ne 0 -or $engineVersion -notmatch "5\\.6") {
    throw "The selected engine must be Unreal Engine 5.6. Detected: $engineVersion"
}

if (-not (Test-Path -LiteralPath $runUat -PathType Leaf)) {
    throw @"
Unreal Engine 5.6 RunUAT.bat was not found.
Set UE_ROOT to the Unreal Engine 5.6 installation directory.
Expected file: $runUat
"@
}

$packageDirectory = [System.IO.Path]::GetFullPath($PackageDirectory)
$packageParent = Split-Path -Parent $packageDirectory
if (-not (Test-Path -LiteralPath $packageParent)) {
    New-Item -ItemType Directory -Path $packageParent -Force | Out-Null
}
if (Test-Path -LiteralPath $packageDirectory) {
    Remove-Item -LiteralPath $packageDirectory -Recurse -Force
}
New-Item -ItemType Directory -Path $packageDirectory -Force | Out-Null

$logFile = Join-Path $packageParent "UE56-Win64-BuildPlugin.log"
$arguments = @(
    "BuildPlugin",
    "-Plugin=$pluginDescriptor",
    "-Package=$packageDirectory",
    "-TargetPlatforms=$TargetPlatform",
    "-Rocket",
    "-NoP4"
)

Write-Host "Building AutoMindAI Companion for Unreal Engine 5.6 ($TargetPlatform)"
Write-Host "Engine: $EngineRoot"
Write-Host "Plugin: $pluginDescriptor"
Write-Host "Package: $packageDirectory"
Write-Host "Log: $logFile"

& $runUat @arguments 2>&1 | Tee-Object -FilePath $logFile
$buildExitCode = $LASTEXITCODE
if ($buildExitCode -ne 0) {
    throw "Unreal BuildPlugin failed with exit code $buildExitCode. See $logFile"
}

$builtDescriptor = Join-Path $packageDirectory "AutoMindAICompanion.uplugin"
if (-not (Test-Path -LiteralPath $builtDescriptor -PathType Leaf)) {
    throw "BuildPlugin returned success but the packaged plugin descriptor is missing: $builtDescriptor"
}

Write-Host "SUCCESS: Unreal Engine 5.6 plugin package created at $packageDirectory"
exit 0
