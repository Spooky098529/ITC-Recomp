@echo off
rem Runs test builds dropped on the share, unattended (docs/windows.md,
rem "The Windows 7 runner"). Put this in the game's folder on the test PC
rem (the one holding the game's files) and start it; it polls the share.
rem
rem A job (written by tools/win7_job.sh): RUNNER\inbox\ holds the build's
rem files, itc_timed.bat, maybe rungame.bat, job_name.txt, job_seconds.txt
rem and job_args.txt, then READY last. The files are copied here; then
rem rungame.bat runs if the job has one, else itc.exe for job_seconds with
rem job_args. Logs and whatever rungame.bat copies to %OUT% end up in
rem RUNNER\results\<job name>\.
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
if exist "%HERE%rungame.bat" del "%HERE%rungame.bat"
rem The build's files here (the job files stay behind).
for %%f in ("%RUNNER%\inbox\*") do (
  if /i not "%%~nxf"=="job_name.txt" if /i not "%%~nxf"=="job_seconds.txt" if /i not "%%~nxf"=="job_args.txt" (
    copy /y "%%f" "%HERE%" >nul
  )
)
del /q "%RUNNER%\inbox\*"
> "%OUT%\started.txt" echo %DATE% %TIME%
rem The job's own script when it sent one (OUT: its results folder; it runs
rem the game with itc_timed.bat), else one run of itc.exe with job_args.
if exist "%HERE%rungame.bat" (
  call "%HERE%rungame.bat"
) else (
  call "%HERE%itc_timed.bat" %SECS% itc
)
cd /d "%HERE%"
set "STATE=finished"
> "%OUT%\done.txt" echo %STATE% %DATE% %TIME%
echo [%TIME%] job %NAME% done: %STATE%
> "%RUNNER%\status.txt" echo idle %DATE% %TIME%
goto poll
