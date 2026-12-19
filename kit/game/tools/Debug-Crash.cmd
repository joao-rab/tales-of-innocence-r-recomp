@echo off
rem Crash diagnosis: NATIV_STOP_TRACE records the calls before a stop and RECOMP_GPU_TRACE_SYNC logs every copy
rem between the GPU and the game's memory. Add set "RECOMP_WATCH=<addresses>" to log writes to a corrupted block.
rem Log: logs\session.log.
setlocal
set "NATIV_STOP_TRACE=1"
set "RECOMP_GPU_TRACE_SYNC=1"
start "" "%~dp0..\TalesOfInnocenceR.exe"
