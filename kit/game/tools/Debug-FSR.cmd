@echo off
rem FSR 3.1 diagnosis: turns FSR on, logs the scene sequence of frames 900 to 903 (RECOMP_MV_SCENES) and why FSR
rem skipped each frame it didn't run (RECOMP_FSR_LOG). Load a save, walk around the field for ~20 seconds, close.
rem Log: logs\session.log.
setlocal
set "RECOMP_FSR=1"
set "RECOMP_FSR_LOG=1"
set "RECOMP_MV_SCENES=900-903"
start "" "%~dp0..\TalesOfInnocenceR.exe"
