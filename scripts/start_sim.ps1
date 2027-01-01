#Requires -Version 5.1
<#
.SYNOPSIS
    一键启动无人机仿真：UE(AirSim) -> PX4 -> QGroundControl

.DESCRIPTION
    启动顺序（不能颠倒，AirSim 必须先开 4560 等 PX4）：
      1. 启动 UE 并进入 -game 模式（或复用已打开的编辑器，等你按 Play）
      2. 等待 4560 进入 LISTENING
      3. 清理旧 PX4 进程
      4. 在新窗口启动 PX4 SITL，等待 4560 进入 ESTABLISHED
      5. 启动 QGroundControl，检查 14550

.PARAMETER Editor
    用编辑器模式打开工程（需要你手动按 Play），而不是 -game 直接运行。

.EXAMPLE
    .\start_sim.ps1
    .\start_sim.ps1 -Editor
#>
param(
    [switch]$Editor
)

$ErrorActionPreference = "Stop"

$Root      = "D:\UAV_simulation"
$UeExe     = "D:\epic\UE_5.5\UE_5.5\Engine\Binaries\Win64\UnrealEditor.exe"
$Project   = Join-Path $Root "Blocks\Blocks.uproject"
$QgcExe    = "D:\QGC4\QGroundControl\QGroundControl.exe"
$Distro    = "Ubuntu-22.04"
$Px4Script = "/mnt/d/UAV_simulation/scripts/run_px4.sh"

function Test-Listening([int]$Port) {
    return [bool](Get-NetTCPConnection -LocalPort $Port -State Listen -ErrorAction SilentlyContinue)
}

function Test-Established([int]$Port) {
    return [bool](Get-NetTCPConnection -LocalPort $Port -State Established -ErrorAction SilentlyContinue)
}

function Wait-For([scriptblock]$Condition, [int]$TimeoutSec) {
    for ($i = 0; $i -lt $TimeoutSec; $i++) {
        if (& $Condition) { return $true }
        Start-Sleep -Seconds 1
    }
    return $false
}

Write-Host ""
Write-Host "=========================================" -ForegroundColor Cyan
Write-Host "  UAV simulation launcher" -ForegroundColor Cyan
Write-Host "=========================================" -ForegroundColor Cyan
Write-Host ""

# ---------- 0. 路径检查 ----------
$missing = @()
foreach ($p in @($UeExe, $Project, $QgcExe)) {
    if (-not (Test-Path $p)) { $missing += $p }
}
if ($missing.Count -gt 0) {
    foreach ($p in $missing) { Write-Host "[ERR] missing: $p" -ForegroundColor Red }
    exit 1
}
Write-Host "[ok] all paths found" -ForegroundColor Green

# ---------- 1. UE / AirSim ----------
if (Test-Listening 4560) {
    Write-Host "[ok] AirSim already listening on 4560, skip UE" -ForegroundColor Green
}
else {
    $ueProc = Get-Process UnrealEditor -ErrorAction SilentlyContinue
    if ($ueProc) {
        Write-Host "[..] Unreal Editor is open but not playing." -ForegroundColor Yellow
        Write-Host "     Press PLAY in the editor now (Alt+P)." -ForegroundColor Yellow
        Write-Host "     Waiting up to 180s for port 4560 ..." -ForegroundColor Yellow
    }
    else {
        Write-Host "[..] launching Unreal Engine (this takes 1-2 min) ..." -ForegroundColor Yellow
        if ($Editor) {
            Start-Process -FilePath $UeExe -ArgumentList "`"$Project`"" -WorkingDirectory (Split-Path $Project)
        }
        else {
            Start-Process -FilePath $UeExe -ArgumentList `
                "`"$Project`"", "-game", "-windowed", "-ResX=1280", "-ResY=720", "-nosplash" `
                -WorkingDirectory (Split-Path $Project)
        }
    }

    if (-not (Wait-For { Test-Listening 4560 } 180)) {
        Write-Host "[ERR] port 4560 did not open within 180s." -ForegroundColor Red
        Write-Host "      - editor mode: did you press Play?" -ForegroundColor Red
        Write-Host "      - game mode  : check UE window for errors" -ForegroundColor Red
        exit 1
    }
    Write-Host "[ok] AirSim listening on 4560" -ForegroundColor Green
}

# ---------- 2. 清理旧 PX4 ----------
Write-Host "[..] stopping old PX4 instance (if any) ..." -ForegroundColor Yellow
try {
    & wsl -d $Distro -u root -e sh -c "pkill -x px4 2>/dev/null; true" 2>&1 | Out-Null
}
catch {
    # WSL 可能输出无害的 systemd 警告，忽略
}
Start-Sleep -Seconds 2

# ---------- 3. 启动 PX4 ----------
Write-Host "[..] starting PX4 SITL in a new window ..." -ForegroundColor Yellow
Start-Process -FilePath "wsl.exe" -ArgumentList `
    "-d", $Distro, "-u", "root", "-e", "bash", $Px4Script

if (-not (Wait-For { Test-Established 4560 } 120)) {
    Write-Host "[ERR] PX4 did not connect to AirSim within 120s." -ForegroundColor Red
    Write-Host "      Check the new PX4 window for error messages." -ForegroundColor Red
    Write-Host "      If it says 'server already running', run the script again." -ForegroundColor Red
    exit 1
}
Write-Host "[ok] PX4 connected to AirSim on 4560" -ForegroundColor Green

# ---------- 4. QGroundControl ----------
if (Get-Process QGroundControl -ErrorAction SilentlyContinue) {
    Write-Host "[ok] QGroundControl already running" -ForegroundColor Green
}
else {
    Write-Host "[..] starting QGroundControl ..." -ForegroundColor Yellow
    Start-Process -FilePath $QgcExe
}

Start-Sleep -Seconds 5
if (Test-Listening 14550) {
    Write-Host "[ok] QGC listening on 14550" -ForegroundColor Green
}
else {
    Write-Host "[warn] 14550 not listening yet (QGC may still be loading)" -ForegroundColor Yellow
}

# ---------- 5. 总结 ----------
Write-Host ""
Write-Host "=========================================" -ForegroundColor Cyan
Write-Host "  READY" -ForegroundColor Green
Write-Host "=========================================" -ForegroundColor Cyan
Write-Host "  UE window  : simulation view"
Write-Host "  PX4 window : keep it open (Ctrl+C to stop)"
Write-Host "  QGC        : top-left should show 'Connected'"
Write-Host ""
Write-Host "  Virtual joystick:"
Write-Host "    Q icon > Application Settings > General > tick 'Virtual joystick'"
Write-Host ""
Write-Host "  Manual fly : Takeoff button / left stick up"
Write-Host "  Script fly : .venv\Scripts\python.exe first_flight.py"
Write-Host ""
