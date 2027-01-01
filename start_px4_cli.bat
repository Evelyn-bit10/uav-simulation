@echo off
chcp 65001 >nul
title PX4 Terminal Control

echo ==========================================
echo   PX4 Command Line Control (via bridge)
echo ==========================================
echo Commands: takeoff [h] / hover / land / forward [m] / back [m]
echo           left [m] / right [m] / up [m] / down [m] / vel f r d y / stop / quit
echo.

wsl -d Ubuntu-24.04 -u root -e /root/diancisium-sitl/flight-env/bin/python /mnt/d/UAV_simulation/scripts/terminal_control.py

echo.
pause
