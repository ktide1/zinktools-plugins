# ZT Auto Masker installer (Windows PowerShell 5.1)
# - picks an install folder (needs ~30 GB free; the drive with the most space is suggested)
# - creates a Python virtual environment, installs PyTorch (CUDA 12.8) and See-through
# - downloads the See-through weights for your GPU profile from Hugging Face
# - tells the ZT Auto Masker effect where it was installed
# Nothing here asks for an account, a key, or personal information.
param([string]$InstallDir = '', [string]$Tier = '', [switch]$Yes)
$ErrorActionPreference = 'Stop'
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$pkg  = Split-Path -Parent $here
$SeeThroughCommit = 'fc4440db7c076518e313f378e28b1504e9886a95'

function Say($m) { Write-Host $m }
function Step($m) { Write-Host ''; Write-Host "== $m" -ForegroundColor Cyan }
function Fail($m) { Write-Host ''; Write-Host "ZT Auto Masker install stopped: $m" -ForegroundColor Red; exit 1 }

Say 'ZT Auto Masker setup'
Say 'WARNING: this is very GPU intensive, it can fail, and the masks are not always accurate.'
Say ''

# ---------- profile
$tierFile = Join-Path $pkg 'profile.txt'
if (-not $Tier) { $Tier = if (Test-Path $tierFile) { (Get-Content $tierFile -Raw).Trim() } else { '3060' } }
if ($Tier -notin @('5090', '3060', 'low')) { $Tier = '3060' }
$vram = 0
try {
    $smi = & nvidia-smi --query-gpu=name,memory.total --format=csv,noheader,nounits 2>$null
    if ($smi) { $parts = ($smi | Select-Object -First 1).Split(','); $gpu = $parts[0].Trim(); $vram = [int]$parts[1].Trim(); Say "GPU: $gpu, $vram MB" }
} catch { }
if ($vram -eq 0) { Fail 'no NVIDIA GPU found (nvidia-smi did not answer). ZT Auto Masker needs an NVIDIA card with 6 GB or more.' }
$suggest = if ($vram -ge 22000) { '5090' } elseif ($vram -ge 11000) { '3060' } else { 'low' }
if ($suggest -ne $Tier) {
    Say "This download is the '$Tier' version, but your card fits the '$suggest' profile better."
    if (-not $Yes) { $a = Read-Host "Use '$suggest' instead? [Y/n]"; if ($a -notmatch '^[nN]') { $Tier = $suggest } } else { $Tier = $suggest }
}
Say "Profile: $Tier"

# ---------- install folder
if (-not $InstallDir) {
    $best = Get-PSDrive -PSProvider FileSystem | Where-Object { $_.Free -gt 0 } | Sort-Object Free -Descending | Select-Object -First 1
    $InstallDir = Join-Path ($best.Root) 'ZinkTools\AutoMasker'
    if (-not $Yes) { $a = Read-Host "Install to $InstallDir ? Press Enter, or type another folder"; if ($a) { $InstallDir = $a } }
}
New-Item -ItemType Directory -Force $InstallDir | Out-Null
$drive = (Get-Item $InstallDir).PSDrive
$freeGB = [math]::Round((Get-PSDrive $drive.Name).Free / 1GB, 1)
Say "Install folder: $InstallDir ($freeGB GB free)"
if ($freeGB -lt 30) { Fail "less than 30 GB free on that drive. Pick a drive with more space." }

# ---------- Python
Step 'Python'
$py = $null
foreach ($v in @('3.12', '3.11', '3.10')) {
    try { $p = & py "-$v" -c "import sys;print(sys.executable)" 2>$null; if ($LASTEXITCODE -eq 0 -and $p) { $py = $p.Trim(); break } } catch { }
}
if (-not $py) {
    try { $p = & python -c "import sys;print(sys.executable if (3,10)<=sys.version_info[:2]<=(3,12) else '')" 2>$null; if ($p) { $py = $p.Trim() } } catch { }
}
if (-not $py) { Fail 'Python 3.10, 3.11 or 3.12 is needed. Install it from python.org (tick "Add python.exe to PATH"), then run Install.bat again.' }
Say "Using $py"

# ---------- files
Step 'Engine files'
New-Item -ItemType Directory -Force (Join-Path $InstallDir 'engine') | Out-Null
Copy-Item (Join-Path $here '*') (Join-Path $InstallDir 'engine') -Force
Set-Content -Path (Join-Path $InstallDir 'profile.txt') -Value $Tier -Encoding ASCII

$st = Join-Path $InstallDir 'see-through'
if (-not (Test-Path (Join-Path $st 'inference\scripts\inference_psd.py'))) {
    Step 'See-through (Apache-2.0) from GitHub'
    $zip = Join-Path $InstallDir 'see-through.zip'
    [Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
    Invoke-WebRequest -UseBasicParsing "https://github.com/shitagaki-lab/see-through/archive/$SeeThroughCommit.zip" -OutFile $zip
    Expand-Archive $zip -DestinationPath $InstallDir -Force
    if (Test-Path $st) { Remove-Item $st -Recurse -Force }
    Rename-Item (Join-Path $InstallDir "see-through-$SeeThroughCommit") 'see-through'
    Remove-Item $zip -Force
}
if (-not (Test-Path (Join-Path $st 'assets'))) { Copy-Item (Join-Path $st 'common\assets') (Join-Path $st 'assets') -Recurse }

# ---------- venv + packages
$venv = Join-Path $InstallDir 'venv'
$vpy = Join-Path $venv 'Scripts\python.exe'
$env:PIP_CACHE_DIR = Join-Path $InstallDir 'pip-cache'
$env:TMP = Join-Path $InstallDir 'tmp'; $env:TEMP = $env:TMP
New-Item -ItemType Directory -Force $env:TMP | Out-Null
if (-not (Test-Path $vpy)) { Step 'Python environment'; & $py -m venv $venv; if ($LASTEXITCODE) { Fail 'could not create the Python environment' } }
& $vpy -m pip install -q --upgrade pip
Step 'PyTorch 2.8 (CUDA 12.8), about 3 GB'
& $vpy -m pip install -q torch==2.8.0+cu128 torchvision==0.23.0+cu128 --index-url https://download.pytorch.org/whl/cu128
if ($LASTEXITCODE) { Fail 'PyTorch did not install' }
Step 'See-through packages'
& $vpy -m pip install -q -r (Join-Path $here 'requirements-zt.txt')
if ($LASTEXITCODE) { Fail 'packages did not install' }
& $vpy -m pip install -q --no-deps -e (Join-Path $st 'common') -e (Join-Path $st 'annotators')
if ($LASTEXITCODE) { Fail 'See-through did not install' }
& $vpy -c "import torch,diffusers,transformers,psd_tools;assert torch.cuda.is_available(),'PyTorch cannot see the GPU (update your NVIDIA driver)';print('PyTorch',torch.__version__,'on',torch.cuda.get_device_name(0))"
if ($LASTEXITCODE) { Fail 'the Python environment does not work (see the message above)' }

# ---------- weights
Step 'AI weights from Hugging Face (OpenRAIL++ licence)'
$repos = @('layerdifforg/seethroughv0.0.2_layerdiff3d', '24yearsold/seethroughv0.0.1_marigold')
$env:HF_HUB_CACHE = if ($env:ZTAM_HF_CACHE) { $env:ZTAM_HF_CACHE } else { Join-Path $InstallDir 'models' }
foreach ($r in $repos) {
    Say "  $r"
    & $vpy -c "from huggingface_hub import snapshot_download as s;print(s('$r',max_workers=16))"
    if ($LASTEXITCODE) { Fail "could not download $r (check your internet connection and run Install.bat again; finished files are kept)" }
}
if ($env:ZTAM_HF_CACHE) { Set-Content -Path (Join-Path $InstallDir 'models.txt') -Value $env:ZTAM_HF_CACHE -Encoding ASCII }

# ---------- tell the effect where we are
$cfg = Join-Path $env:APPDATA 'ZinkTools\AutoMasker'
New-Item -ItemType Directory -Force $cfg | Out-Null
Set-Content -Path (Join-Path $cfg 'home.txt') -Value $InstallDir -Encoding ASCII
Step 'Done'
Say "Installed to $InstallDir (profile $Tier)."
Say 'Next: copy ZT_AutoMasker.aex into your After Effects Plug-ins folder (see INSTALL - Windows.txt), restart After Effects,'
Say 'put Effect > Zink Rig > ZT Auto Masker on a character layer and click "Mask this layer...".'
