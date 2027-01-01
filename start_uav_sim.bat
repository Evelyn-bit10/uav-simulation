@echo off
chcp 65001 >nul
title UAV Simulation Launcher

echo ==========================================
echo   UAV Simulation : PX4 + Gazebo + UE
echo ==========================================
echo.

echo [1/3] Starting PX4 + Gazebo (trial_area world, X500 at B point)...
start "PX4 + Gazebo" wsl -d Ubuntu-24.04 -u root -e bash /mnt/d/UAV_simulation/scripts/start_trial_sitl.sh
timeout /t 8 /nobreak >nul

echo [2/3] Starting PX4-UE bridge...
start "PX4-UE Bridge" wsl -d Ubuntu-24.04 -u root -e bash /mnt/d/UAV_simulation/scripts/start_ue_bridge.sh
timeout /t 2 /nobreak >nul

echo [3/3] Starting Unreal Editor (DianCiSium)...
call "D:\UEWork\PX4Handoff\DianCiSium\Start_Offline.cmd" -EngineRoot D:\epic\UE_5.8

echo.
echo All started.
echo   - Gazebo window : trial area + X500 at B point
echo   - UE            : click Play -^> outdoor scene -^> results -^> route log
echo   - Do not close the PX4 / Bridge windows.
echo.
pause
