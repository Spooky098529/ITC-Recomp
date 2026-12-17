@echo off
rem One timed run of itc.exe for the Windows 7 runner (win7_runner.bat):
rem   set "ARGS=<itc flags>" & call itc_timed.bat <seconds> <label>
rem Its log goes to %OUT%\<label>.log (a crash log to <label>-crash.log),
rem and a line to %OUT%\runs.txt saying whether it was still running.
setlocal
set "SECS=%~1"
set "LABEL=%~2"
cd /d "%~dp0"
taskkill /im itc.exe /f >nul 2>&1
if not exist logs mkdir logs
if exist "logs\%LABEL%.log" del "logs\%LABEL%.log"
if exist "logs\crash.log" del "logs\crash.log"
echo [%TIME%] %LABEL%: %SECS% s, %ARGS%
start "" "%~dp0itc.exe" --first_time_launch=false --log_file=logs\%LABEL%.log %ARGS%
timeout /t %SECS% /nobreak >nul
set "STATE=ran to the end"
tasklist /fi "imagename eq itc.exe" | find /i "itc.exe" >nul || set "STATE=exited before the end"
taskkill /im itc.exe /f >nul 2>&1
timeout /t 3 /nobreak >nul
if exist "logs\%LABEL%.log" copy /y "logs\%LABEL%.log" "%OUT%\%LABEL%.log" >nul
if exist "logs\crash.log" move /y "logs\crash.log" "%OUT%\%LABEL%-crash.log" >nul
>> "%OUT%\runs.txt" echo %LABEL%: %STATE% (%SECS% s, %ARGS%)
endlocal
