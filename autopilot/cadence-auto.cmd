@echo off
set ROOT=%~dp0
dotnet run --project "%ROOT%src\CadenceAuto.Cli\CadenceAuto.Cli.csproj" -- %*
