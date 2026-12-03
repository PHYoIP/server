@rem    author          Oliver Blaser
@rem    date            03.12.2026
@rem    copyright       GPL-3.0 - Copyright (c) 2026 Oliver Blaser

@rem Locates MSBuild of the newest Visual Studio installation and forwards all arguments to it.
@rem Only VS 2026 (18.0) or newer with the C++ build tools is considered, the project uses the v145 toolset.
@rem No Developer Command Prompt (VsDevCmd.bat) is needed, the C++ targets set up the toolchain themselves.
@rem
@rem Usage (in build/):
@rem   msbuild.bat "vs\PHYoIP Server.sln" -p:Configuration=Debug -p:Platform=x64

@echo off

for /f "usebackq delims=" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -prerelease -products * -version 18.0 -requires Microsoft.Component.MSBuild Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -find MSBuild\**\Bin\MSBuild.exe`) do (
    "%%i" %*
    exit /b
)

echo ERROR: MSBuild not found 1>&2
exit /b 1
