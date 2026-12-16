@echo off
rem Halo: Combat Evolved campaign as Hanzo with an AI Mercy pocket (modded build in mod-runtime).
rem Saves are kept separate from the unmodified game in saves\hanzo.
cd /d "%~dp0mod-runtime"
if not exist "%~dp0saves\hanzo" mkdir "%~dp0saves\hanzo"
set HALO_DATA_ROOT=%~dp0mod-runtime
set HALO_SAVE_ROOT=%~dp0saves\hanzo
set HALO_HANZO_MERCY=1
set HALO_UPDATE_AUTO=false
set HALO_CRASH_REPORTS=no
rem The game's own log of this session (sound device, mod events) goes to mod-runtime\play.log
start "" /min cmd /c ""%~dp0mod-runtime\halo.exe" 2> "%~dp0mod-runtime\play.log""
