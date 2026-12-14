@echo off
rem Opens the viewer example in Visual Studio, with the environment variables that it needs. Adapt the two folders:
set OSG_DIR=C:\lib\OpenSceneGraph
set QTDIR=C:\lib\Qt\6.8.0\msvc2022_64

rem The DLL files are needed to run the viewer. If OpenSceneGraph is not installed, they are in the folder build
set PATH=%OSG_DIR%\bin;%OSG_DIR%\build\bin;%QTDIR%\bin;%PATH%

set VSWHERE="%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
for /f "usebackq delims=" %%d in (`%VSWHERE% -latest -property productPath`) do start "" "%%d" "%~dp0examples\SimpleViewerExampleQt\SimpleViewerExampleQt.sln"
