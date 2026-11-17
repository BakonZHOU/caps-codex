@echo off
call "%~dp0build-plugin.cmd"
if errorlevel 1 exit /b 1
call "%~dp0test-native.cmd"
exit /b %errorlevel%
