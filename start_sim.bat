@echo off
chcp 65001 >nul
title UAV Simulation Launcher
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0scripts\start_sim.ps1" %*
echo.
echo Press any key to close this window (simulation keeps running).
pause >nul
