[CmdletBinding()]
param(
    [string] $EngineRoot = $env:UE_ROOT,
    [string] $PackageDirectory,
    [ValidateSet("Win64")]
    [string] $TargetPlatform = "Win64",
    [string] $RequiredVersion
)

$ErrorActionPreference = "Stop"

$pluginDescriptor = Join-Path $PSScriptRoot "AutoMindAICompanion.uplugin"
if (-not (Test-Path -LiteralPath $pluginDescriptor -PathType Leaf)) {
    throw "Plugin descriptor not found: $pluginDescriptor"
}

if ([string]::IsNullOrWhiteSpace($EngineRoot)) {
    throw "Set UE_ROOT to the Unreal Engine installation directory, or pass -EngineRoot."
}

$EngineRoot = [System.IO.Path]::GetFullPath($EngineRoot)
$editor = Join-Path $EngineRoot "Engine\Binaries\Win64\UnrealEditor.exe"
$runUat = Join-Path $EngineRoot "Engine\Build\BatchFiles\RunUAT.bat"

if (-not (Test-Path -LiteralPath $editor -PathType Leaf)) {
    throw "UnrealEditor.exe was not found: $editor"
}
if (-not (Test-Path -LiteralPath $runUat -PathType Leaf)) {
    throw "RunUAT.bat was not found: $runUat"
}

$engineVersionOutput = (& $editor -version 2>&1 | Out-String)
$versionExitCode = $LASTEXITCODE
if ($versionExitCode -ne 0) {
    throw "Could not query the installed Unreal Engine version. Output: $engineVersionOutput"
}

$versionMatch = [regex]::Match($engineVersionOutput, '(?<major>\d+)\.(?<minor>\d+)(?:\.(?<patch>\d+))?')
if (-not $versionMatch.Success) {
    throw "Could not parse Unreal Engine version from: $engineVersionOutput"
}

$major = [int]$versionMatch.Groups["major"].Value
$minor = [int]$versionMatch.Groups["minor"].Value
$patch = 0
if ($versionMatch.Groups["patch"].Success) {
    $patch = [int]$versionMatch.Groups["patch"].Value
}

if ($major -ne 5 -or $minor -gt 9) {
    throw "AutoMindAI Companion currently targets Unreal Engine 5.0 through 5.9. Detected: $major.$minor.$patch. UE 5.10+ requires a compatibility audit."
}
if (-not [string]::IsNullOrWhiteSpace($RequiredVersion) -and "$major.$minor" -ne $RequiredVersion) {
    throw "This compatibility wrapper requires UE $RequiredVersion; detected UE $major.$minor."
}

if ([string]::IsNullOrWhiteSpace($PackageDirectory)) {
    $PackageDirectory = Join-Path $PSScriptRoot "BuildOutput\UE$major.$minor-$TargetPlatform"
}
$PackageDirectory = [System.IO.Path]::GetFullPath($PackageDirectory)

$packageParent = Split-Path -Parent $PackageDirectory
if (-not (Test-Path -LiteralPath $packageParent)) {
    New-Item -ItemType Directory -Path $packageParent -Force | Out-Null
}
if (Test-Path -LiteralPath $PackageDirectory) {
    throw "Package directory already exists; choose a fresh -PackageDirectory or remove the generated output explicitly: $PackageDirectory"
}
New-Item -ItemType Directory -Path $PackageDirectory -Force | Out-Null

$logFile = Join-Path $packageParent "UE$major.$minor-$TargetPlatform-BuildPlugin.log"
$arguments = @(
    "BuildPlugin",
    "-Plugin=$pluginDescriptor",
    "-Package=$PackageDirectory",
    "-TargetPlatforms=$TargetPlatform",
    "-Rocket",
    "-NoP4"
)

Write-Host "Building AutoMindAI Companion for Unreal Engine $major.$minor.$patch ($TargetPlatform)"
Write-Host "Engine: $EngineRoot"
Write-Host "Plugin: $pluginDescriptor"
Write-Host "Package: $PackageDirectory"
Write-Host "Log: $logFile"

& $runUat @arguments 2>&1 | Tee-Object -FilePath $logFile
$buildExitCode = $LASTEXITCODE
if ($buildExitCode -ne 0) {
    throw "Unreal BuildPlugin failed with exit code $buildExitCode. See $logFile"
}

$builtDescriptor = Join-Path $PackageDirectory "AutoMindAICompanion.uplugin"
if (-not (Test-Path -LiteralPath $builtDescriptor -PathType Leaf)) {
    throw "BuildPlugin returned success but the packaged plugin descriptor is missing: $builtDescriptor"
}

Write-Host "SUCCESS: Unreal Engine $major.$minor plugin package created at $PackageDirectory" 
