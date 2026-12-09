param(
    [string]$CondaExecutable = "conda",
    [string]$EnvironmentName = "automindai-aligner"
)

$ErrorActionPreference = "Stop"

# Resolve the requested Conda command without relying on an undefined variable.
$conda = Get-Command $CondaExecutable -ErrorAction SilentlyContinue
if (-not $conda) {
    throw "Conda/Miniforge was not found. Install Miniforge first, then rerun this script."
}

if ($conda.CommandType -eq "Application") {
    $condaCommand = $conda.Source
} else {
    # Functions/aliases (for example, from a Conda PowerShell hook) can be invoked by name.
    $condaCommand = $conda.Name
}

function Get-EnvironmentPath {
    $json = & $condaCommand env list --json
    if ($LASTEXITCODE -ne 0) {
        throw "Conda could not list its environments."
    }

    $listing = ($json | Out-String) | ConvertFrom-Json
    $suffix = "[\\/]$([regex]::Escape($EnvironmentName))$"
    return $listing.envs |
        Where-Object { $_ -match $suffix } |
        Select-Object -First 1
}

$environmentPath = Get-EnvironmentPath
if (-not $environmentPath) {
    Write-Host "Creating isolated MFA environment: $EnvironmentName"
    & $condaCommand create --yes --name $EnvironmentName --channel conda-forge "montreal-forced-aligner=3.3.8"
    if ($LASTEXITCODE -ne 0) {
        throw "Conda failed to install Montreal Forced Aligner."
    }

    # Resolve the actual prefix after creation; the first lookup is expected to be empty.
    $environmentPath = Get-EnvironmentPath
    if (-not $environmentPath) {
        throw "Conda created the environment but did not report its installation path."
    }
} else {
    Write-Host "Using existing MFA environment: $environmentPath"
}

$mfaRoot = Join-Path $env:LOCALAPPDATA "AutoMindAI\\MFA"
New-Item -ItemType Directory -Force -Path $mfaRoot | Out-Null
$env:MFA_ROOT_DIR = $mfaRoot

Write-Host "Downloading Russian acoustic model and pronunciation dictionary..."
& $condaCommand run --no-capture-output --prefix $environmentPath mfa model download acoustic russian_mfa
if ($LASTEXITCODE -ne 0) {
    throw "Failed to download the Russian acoustic model."
}
& $condaCommand run --no-capture-output --prefix $environmentPath mfa model download dictionary russian_mfa
if ($LASTEXITCODE -ne 0) {
    throw "Failed to download the Russian pronunciation dictionary."
}

$mfaExecutableOutput = & $condaCommand run --no-capture-output --prefix $environmentPath python -c "import shutil; print(shutil.which('mfa') or '')"
if ($LASTEXITCODE -ne 0) {
    throw "Could not query the MFA executable inside the Conda environment."
}
$mfaExecutable = (($mfaExecutableOutput | Select-Object -Last 1) | Out-String).Trim()
if (-not $mfaExecutable -or -not (Test-Path -LiteralPath $mfaExecutable -PathType Leaf)) {
    throw "Could not locate mfa executable inside the Conda environment."
}

[Environment]::SetEnvironmentVariable("AUTOMINDAI_MFA_ENV_ROOT", $environmentPath, "User")
[Environment]::SetEnvironmentVariable("AUTOMINDAI_MFA_EXECUTABLE", $mfaExecutable, "User")
[Environment]::SetEnvironmentVariable("AUTOMINDAI_MFA_DICTIONARY", "russian_mfa", "User")
[Environment]::SetEnvironmentVariable("AUTOMINDAI_MFA_ACOUSTIC_MODEL", "russian_mfa", "User")
[Environment]::SetEnvironmentVariable("MFA_ROOT_DIR", $mfaRoot, "User")

# Make the settings available to this PowerShell process as well.
$env:AUTOMINDAI_MFA_ENV_ROOT = $environmentPath
$env:AUTOMINDAI_MFA_EXECUTABLE = $mfaExecutable
$env:AUTOMINDAI_MFA_DICTIONARY = "russian_mfa"
$env:AUTOMINDAI_MFA_ACOUSTIC_MODEL = "russian_mfa"

Write-Host ""
Write-Host "Russian phoneme alignment is installed."
Write-Host "Conda environment: $environmentPath"
Write-Host "MFA executable: $mfaExecutable"
Write-Host "MFA data: $mfaRoot"
Write-Host "Restart AutoMindAI so it can read the new environment variables."
