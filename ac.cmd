@echo off
setlocal
set ROOT=%~dp0
set EXE=%ROOT%build\windows-mingw\bin\ac.exe
if not exist "%EXE%" set EXE=%ROOT%build\windows-x64\bin\ac.exe
if not exist "%EXE%" set EXE=%ROOT%build\windows-x64\bin\Release\ac.exe
if not exist "%EXE%" (
  echo ac.exe not found. Build first: tools\build.ps1
  exit /b 30
)
"%EXE%" %*
