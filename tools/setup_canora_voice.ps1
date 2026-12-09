param(
    [Parameter(Mandatory = $true)]
    [string]$ModelDirectory
)

$ErrorActionPreference = "Stop"
$ModelDirectory = [System.IO.Path]::GetFullPath($ModelDirectory)
New-Item -ItemType Directory -Force -Path $ModelDirectory | Out-Null

Write-Host "Installing Canora runtime dependencies into the selected Python environment..."
python -m pip install --upgrade pip
python -m pip install numpy onnxruntime "ruaccent @ https://github.com/Den4ikAI/ruaccent/archive/3ac0ad5f6508f6c1a4a604220042232c70a7baf9.zip"
python -m pip install --upgrade huggingface_hub

Write-Host "Downloading Canora Russian model files. This is an explicit, user-started download."
hf download empiriolabsai/canora-russian --local-dir $ModelDirectory

Write-Host "Warming up Russian G2P and RUAccent resources. First use may download about 690 MB."
$env:HF_HUB_OFFLINE = "0"
@'
import importlib.util
import sys
from pathlib import Path
model_dir = Path(sys.argv[1])
spec = importlib.util.spec_from_file_location("canora_setup_g2p", model_dir / "g2p_ru.py")
module = importlib.util.module_from_spec(spec)
sys.modules[spec.name] = module
spec.loader.exec_module(module)
module.RussianG2P()
print("Canora G2P setup completed.")
'@ | python - $ModelDirectory

Write-Host "Canora setup finished. Configure the voice.* paths in AutoMindAI."
