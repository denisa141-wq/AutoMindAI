[CmdletBinding()]
param(
    [string]$EnvironmentDirectory = ".venv-whisper",
    [string]$ModelDirectory = "models/whisper-small",
    [string]$Python = "py -3.12"
)
$ErrorActionPreference = "Stop"
$root = (Get-Location).Path
$venv = Join-Path $root $EnvironmentDirectory
$model = Join-Path $root $ModelDirectory
if (-not (Test-Path $venv)) {
    Write-Host "Creating isolated Python environment..."
    if ($Python -eq "py -3.12") { & py -3.12 -m venv $venv }
    else { & $Python -m venv $venv }
    if ($LASTEXITCODE -ne 0) { throw "Python environment creation failed." }
}
$pythonExe = Join-Path $venv "Scripts/python.exe"
& $pythonExe -m pip install --upgrade pip
if ($LASTEXITCODE -ne 0) { throw "pip upgrade failed." }
& $pythonExe -m pip install faster-whisper huggingface_hub
if ($LASTEXITCODE -ne 0) { throw "Faster-Whisper installation failed." }
New-Item -ItemType Directory -Force -Path $model | Out-Null
& $pythonExe -c "from huggingface_hub import snapshot_download; snapshot_download('Systran/faster-whisper-small', local_dir=r'$model')"
if ($LASTEXITCODE -ne 0) { throw "Whisper model download failed." }
Write-Host ""
Write-Host "Offline Russian STT setup completed."
Write-Host "Python: $pythonExe"
Write-Host "Model:  $model"
Write-Host "Set voice.stt.enabled=true and configure voice.stt.python / voice.stt.model_dir."
