param(
    [Parameter(Mandatory = $true)]
    [string]$ModelDirectory,
    [string]$EnvironmentDirectory = ".venv-qwen3",
    [string]$Python = "py"
)

$ErrorActionPreference = "Stop"
$ModelDirectory = [System.IO.Path]::GetFullPath($ModelDirectory)
$EnvironmentDirectory = [System.IO.Path]::GetFullPath($EnvironmentDirectory)

Write-Host "Creating an isolated Python environment for Qwen3-TTS..."
if (-not (Test-Path $EnvironmentDirectory)) {
    & $Python -3.12 -m venv $EnvironmentDirectory
    if ($LASTEXITCODE -ne 0) { throw "Could not create the Qwen3-TTS Python 3.12 environment." }
}
$VenvPython = Join-Path $EnvironmentDirectory "Scripts\python.exe"
if (-not (Test-Path $VenvPython)) { throw "Python environment is incomplete: $VenvPython" }
& $VenvPython --version
if ($LASTEXITCODE -ne 0) { throw "The isolated Python runtime did not start." }

& $VenvPython -m pip install --upgrade pip
if ($LASTEXITCODE -ne 0) { throw "pip upgrade failed." }

Write-Host "Installing PyTorch and Qwen3-TTS dependencies. This may require a large download."
& $VenvPython -m pip install torch torchaudio
if ($LASTEXITCODE -ne 0) { throw "PyTorch installation failed." }
& $VenvPython -m pip install qwen-tts
if ($LASTEXITCODE -ne 0) { throw "qwen-tts installation failed." }

New-Item -ItemType Directory -Force -Path $ModelDirectory | Out-Null
Write-Host "Downloading Qwen3-TTS 1.7B VoiceDesign model explicitly requested by the user..."
& $VenvPython -m pip install --upgrade "huggingface_hub[cli]"
if ($LASTEXITCODE -ne 0) { throw "huggingface_hub installation failed." }
& (Join-Path $EnvironmentDirectory "Scripts\hf.exe") download Qwen/Qwen3-TTS-12Hz-1.7B-VoiceDesign --local-dir $ModelDirectory
if ($LASTEXITCODE -ne 0) { throw "Qwen3-TTS model download failed." }

Write-Host ""
Write-Host "Setup finished. Configure these values in config/default.ini:"
Write-Host "voice.qwen3.python = $VenvPython"
Write-Host "voice.qwen3.model_dir = $ModelDirectory"
Write-Host "voice.qwen3.device = auto"
Write-Host "The model is stored locally; synthesis is configured to run offline."
