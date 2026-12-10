@echo off
setlocal

set "ROOT=%~dp0.."
set "TEST_DIR=%TEMP%\tinycc-tests-%RANDOM%-%RANDOM%"
set "RESULT=1"

if not exist "%TEST_DIR%" mkdir "%TEST_DIR%"
if errorlevel 1 goto failed

gcc -std=c11 -Wall -Wextra "%ROOT%\compiler.c" -o "%TEST_DIR%\tinycc.exe"
if errorlevel 1 goto failed

"%TEST_DIR%\tinycc.exe" "%ROOT%\examples\arithmetic.tc" "%TEST_DIR%\arithmetic.exe"
if errorlevel 1 goto failed

"%TEST_DIR%\arithmetic.exe" > "%TEST_DIR%\actual.txt"
if errorlevel 1 goto failed

set "ACTUAL="
set /p "ACTUAL="<"%TEST_DIR%\actual.txt"
if not "%ACTUAL%"=="42" goto failed

for %%F in (undeclared duplicate) do (
    "%TEST_DIR%\tinycc.exe" "%ROOT%\tests\invalid_%%F.tc" "%TEST_DIR%\invalid.exe" >nul 2>&1
    if not errorlevel 1 goto failed
)

set "RESULT=0"
echo All tests passed.
goto cleanup

:failed
echo Tests failed.

:cleanup
if exist "%TEST_DIR%" rmdir /s /q "%TEST_DIR%"
exit /b %RESULT%
