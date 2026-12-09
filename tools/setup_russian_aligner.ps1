param(
    [string]$CondaExecutable = "conda",
    [string]$EnvironmentName = "automindai-aligner"
)

$ErrorActionPreference = "Stop"
$conda = Get-Command $CondaExecutable -ErrorAction SilentlyContinue
if (-not $conda) {
    throw "Conda/Miniforge was not found. Install Miniforge first, then rerun this script."
}
$condaCommand = $condaCommand
if (-not $condaCommand) {
    $condaApplication = Get-Command "conda.exe" -ErrorAction SilentlyContinue
    if (-not $condaApplication) {
        $condaApplication = Get-Command "conda.bat" -ErrorAction SilentlyContinue
    }
    if ($condaApplication) { $condaCommand = $condaApplication.Source }
}
if (-not $condaCommand) {
    throw "Could not resolve the Conda executable. Run this script from a Miniforge Prompt."
}

$envList = & $condaCommand env list --json | ConvertFrom-Json
$environmentPath = $envList.envs | Where-Object { $_ -match "[\\/]$([regex]::Escape($EnvironmentName))$" } | Select-Object -First 1
if (-not $environmentPath) {
    Write-Host "Creating isolated MFA environment: $EnvironmentName"
    & $condaCommand create --yes --name $EnvironmentName --channel conda-forge "montreal-forced-aligner=3.3.8"
    if ($LASTEXITCODE -ne 0) { throw "Conda failed to install Montreal Forced Aligner." }
} else {
    Write-Host "Using existing MFA environment: $environmentPath"
}

$mfaRoot = Join-Path $env:LOCALAPPDATA "AutoMindAI\MFA"
New-Item -ItemType Directory -Force -Path $mfaRoot | Out-Null
$env:MFA_ROOT_DIR = $mfaRoot

Write-Host "Downloading Russian acoustic model and pronunciation dictionary..."
& $condaCommand run --no-capture-output --name $EnvironmentName mfa model download acoustic russian_mfa
if ($LASTEXITCODE -ne 0) { throw "Failed to download the Russian acoustic model." }
& $condaCommand run --no-capture-output --name $EnvironmentName mfa model download dictionary russian_mfa
if ($LASTEXITCODE -ne 0) { throw "Failed to download the Russian pronunciation dictionary." }

$mfaExecutable = (& $condaCommand run --no-capture-output --name $EnvironmentName python -c "import shutil; print(shutil.which('mfa') or '')" | Select-Object -Last 1).Trim()
if (-not $mfaExecutable -or -not (Test-Path $mfaExecutable)) {
    throw "Could not locate mfa executable inside the Conda environment."
}

[Environment]::SetEnvironmentVariable("AUTOMINDAI_MFA_ENV_ROOT", $environmentPath, "User")
[Environment]::SetEnvironmentVariable("AUTOMINDAI_MFA_EXECUTABLE", $mfaExecutable, "User")
[Environment]::SetEnvironmentVariable("AUTOMINDAI_MFA_DICTIONARY", "russian_mfa", "User")
[Environment]::SetEnvironmentVariable("AUTOMINDAI_MFA_ACOUSTIC_MODEL", "russian_mfa", "User")
[Environment]::SetEnvironmentVariable("MFA_ROOT_DIR", $mfaRoot, "User")

Write-Host ""
Write-Host "Russian phoneme alignment is installed."
Write-Host "MFA executable: $mfaExecutable"
Write-Host "MFA data: $mfaRoot"
Write-Host "Restart AutoMindAI so it can read the new environment variables."
