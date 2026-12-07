@echo off
rem Builds SPV3.4.exe from Spv3Launcher.cs with the C# compiler that comes with .NET Framework 4 (part of Windows).
setlocal
cd /d "%~dp0"
set "CSC=%WINDIR%\Microsoft.NET\Framework64\v4.0.30319\csc.exe"
if not exist "%CSC%" set "CSC=%WINDIR%\Microsoft.NET\Framework\v4.0.30319\csc.exe"
if not exist "%CSC%" ( echo C# compiler not found & exit /b 1 )
"%CSC%" /nologo /target:winexe /optimize+ /platform:anycpu /win32icon:spv3.ico /resource:spv3.ico,spv3.ico /resource:spv3_profile.sav,spv3_profile.sav /resource:home.jpg,home.jpg /resource:logo.png,logo.png /resource:controller.png,controller.png /r:System.dll,System.Core.dll,System.Drawing.dll,System.Windows.Forms.dll,System.Management.dll,System.Web.Extensions.dll /out:SPV3.4.exe Spv3Launcher.cs
if errorlevel 1 exit /b 1
echo built SPV3.4.exe
