@echo off
rem Runs test builds dropped on the share, unattended (docs/windows.md,
rem "The Windows 7 runner"). Put this in the game's folder on the test PC
rem (the one holding the game's files) and start it; it polls the share.
rem
rem A job (written by tools/win7_job.sh): RUNNER\inbox\ holds the build's
rem files, job_name.txt, job_seconds.txt and job_args.txt, then READY last.
rem The files are copied here, itc.exe runs for job_seconds with job_args,
rem and its log goes to RUNNER\results\<job name>\.
setlocal EnableExtensions
set "RUNNER=Z:\ITC\WIN7\RUNNER"
if not "%~1"=="" set "RUNNER=%~1"
set "HERE=%~dp0"
cd /d "%HERE%"
if not exist "%RUNNER%\inbox" mkdir "%RUNNER%\inbox"
if not exist "%RUNNER%\results" mkdir "%RUNNER%\results"
echo Watching %RUNNER%\inbox (Ctrl+C to stop)
> "%RUNNER%\status.txt" echo idle %DATE% %TIME%

:poll
if exist "%RUNNER%\inbox\READY" goto job
timeout /t 10 /nobreak >nul
goto poll

:job
del "%RUNNER%\inbox\READY"
set "NAME=job"
set "SECS=60"
set "ARGS="
if exist "%RUNNER%\inbox\job_name.txt" set /p NAME=<"%RUNNER%\inbox\job_name.txt"
if exist "%RUNNER%\inbox\job_seconds.txt" set /p SECS=<"%RUNNER%\inbox\job_seconds.txt"
if exist "%RUNNER%\inbox\job_args.txt" set /p ARGS=<"%RUNNER%\inbox\job_args.txt"
set "OUT=%RUNNER%\results\%NAME%"
if not exist "%OUT%" mkdir "%OUT%"
echo [%TIME%] job %NAME%: %SECS% s, %ARGS%
> "%RUNNER%\status.txt" echo running %NAME% %DATE% %TIME%
taskkill /im itc.exe /f >nul 2>&1
rem The build's files here (the job files stay behind).
for %%f in ("%RUNNER%\inbox\*") do (
  if /i not "%%~nxf"=="job_name.txt" if /i not "%%~nxf"=="job_seconds.txt" if /i not "%%~nxf"=="job_args.txt" (
    copy /y "%%f" "%HERE%" >nul
  )
)
del /q "%RUNNER%\inbox\*"
if not exist "%HERE%logs" mkdir "%HERE%logs"
if exist "%HERE%logs\run.log" del "%HERE%logs\run.log"
> "%OUT%\started.txt" echo %DATE% %TIME%
start "" "%HERE%itc.exe" --first_time_launch=false --log_file=logs\run.log %ARGS%
timeout /t %SECS% /nobreak >nul
set "STATE=ran to the end"
tasklist /fi "imagename eq itc.exe" | find /i "itc.exe" >nul || set "STATE=exited before the end"
taskkill /im itc.exe /f >nul 2>&1
timeout /t 3 /nobreak >nul
if exist "%HERE%logs\run.log" copy /y "%HERE%logs\run.log" "%OUT%\itc.log" >nul
if exist "%HERE%logs\crash.log" move /y "%HERE%logs\crash.log" "%OUT%\crash.log" >nul
> "%OUT%\done.txt" echo %STATE% %DATE% %TIME%
echo [%TIME%] job %NAME% done: %STATE%
> "%RUNNER%\status.txt" echo idle %DATE% %TIME%
goto poll
