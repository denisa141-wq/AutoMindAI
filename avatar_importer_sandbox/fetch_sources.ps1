$ErrorActionPreference = 'Stop'
$Root = Split-Path -Parent $MyInvocation.MyCommand.Path
$Sources = Join-Path $Root 'sources'
New-Item -ItemType Directory -Force -Path $Sources | Out-Null
function Invoke-Checked([string]$Exe,[string[]]$Args) {
  & $Exe @Args
  if ($LASTEXITCODE -ne 0) { throw "$Exe failed with exit code $LASTEXITCODE" }
}
if (-not (Get-Command git -ErrorAction SilentlyContinue)) { throw 'Git is required.' }
if (-not (Get-Command npm -ErrorAction SilentlyContinue)) { throw 'Node.js 20+ and npm are required.' }
$Ara = Join-Path $Sources '3d-gen'
if (-not (Test-Path $Ara)) { Invoke-Checked 'git' @('clone','--depth','1','https://github.com/olatunde85/3d-gen.git',$Ara) }
Push-Location $Ara
try { Invoke-Checked 'npm' @('install'); Invoke-Checked 'npm' @('run','setup-assets') } finally { Pop-Location }
$Mh = Join-Path $Sources 'makehuman'
if (-not (Test-Path $Mh)) { Invoke-Checked 'git' @('clone','--depth','1','https://github.com/makehumancommunity/makehuman.git',$Mh) }
Write-Host 'Sources acquired. Review upstream LICENSE files before redistribution.'