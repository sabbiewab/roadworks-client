@echo off
setlocal
cd /d "%~dp0"
if not exist build mkdir build

set "SDK=build\swml\sdk"
if not exist "%SDK%\swml_v4.h" (
  echo The SWML SDK is missing. Run: git clone https://github.com/kiVts/swml build\swml
  exit /b 1
)

where cl >nul 2>nul && goto msvc
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if exist "%VSWHERE%" (
  for /f "usebackq delims=" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSDIR=%%i"
)
if not defined VSDIR (
  echo No C++ compiler found. Install Visual Studio 2022 Build Tools with the C++ workload.
  exit /b 1
)
call "%VSDIR%\VC\Auxiliary\Build\vcvars64.bat" >nul

:msvc
set "FLAGS=/nologo /std:c++20 /permissive- /O2 /EHsc /MT /utf-8 /W4 /DWIN32_LEAN_AND_MEAN /DNOMINMAX /DUNICODE /D_UNICODE /Isrc /I%SDK% /Fobuild\ /Fdbuild\"
set "LIBS=user32.lib kernel32.lib gdi32.lib opengl32.lib winmm.lib"
cl %FLAGS% /LD src\roadworks_client.cpp /Fe:build\roadworks_client.dll /link /NOLOGO %LIBS% || exit /b 1
cl %FLAGS% /DROADWORKS_CLIENT_BETA /LD src\roadworks_client.cpp /Fe:build\roadworks_client_beta.dll /link /NOLOGO %LIBS% || exit /b 1
if /i "%~1"=="test" (
  cl %FLAGS% /DROADWORKS_CLIENT_TEST /LD src\roadworks_client.cpp /Fe:build\roadworks_client_test.dll /link /NOLOGO /MAP:build\roadworks_client_test.map %LIBS% || exit /b 1
  cl %FLAGS% test\minimap_test.cpp /Fe:build\minimap_test.exe /link /NOLOGO %LIBS% || exit /b 1
  cl %FLAGS% test\host_test.cpp /Fe:build\host_test.exe /link /NOLOGO %LIBS% || exit /b 1
  cl %FLAGS% test\route_test.cpp /Fe:build\route_test.exe /link /NOLOGO %LIBS% || exit /b 1
)
set "OUT=build\mod\roadworks_client"
if exist build\mod rmdir /s /q build\mod
mkdir "%OUT%" || exit /b 1
copy /y build\roadworks_client.dll "%OUT%\" >nul || exit /b 1
for %%f in (mod.ini README.md CHANGELOG.md settings.default.ini settings.schema.json) do copy /y "%%f" "%OUT%\" >nul || exit /b 1
if exist LICENSE copy /y LICENSE "%OUT%\" >nul
xcopy /e /i /y /q assets "%OUT%\assets" >nul || exit /b 1
powershell -NoProfile -Command "Compress-Archive -Force -Path 'build\mod\roadworks_client' -DestinationPath 'roadworks_client.zip'" || exit /b 1
set "BETA=build\mod\roadworks_client_beta"
mkdir "%BETA%" || exit /b 1
copy /y build\roadworks_client_beta.dll "%BETA%\" >nul || exit /b 1
for %%f in (README.md CHANGELOG.md settings.default.ini settings.schema.json) do copy /y "%%f" "%BETA%\" >nul || exit /b 1
copy /y beta\mod.ini "%BETA%\" >nul || exit /b 1
if exist LICENSE copy /y LICENSE "%BETA%\" >nul
xcopy /e /i /y /q assets "%BETA%\assets" >nul || exit /b 1
powershell -NoProfile -Command "Compress-Archive -Force -Path 'build\mod\roadworks_client_beta' -DestinationPath 'roadworks_client_beta.zip'" || exit /b 1
echo Built build\mod\roadworks_client, roadworks_client_beta and their zips
