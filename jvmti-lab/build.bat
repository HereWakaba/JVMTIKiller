@echo off
setlocal
if "%JAVA_HOME%"=="" (
    echo JAVA_HOME is required.
    exit /b 2
)
if "%VCVARS%"=="" (
    echo VCVARS is required.
    exit /b 3
)
cd /d "%~dp0"
if not exist native mkdir native
call "%VCVARS%" x64
if errorlevel 1 exit /b 4
cl /nologo /std:c++17 /EHsc /MT /O2 /W3 ^
    /I"%JAVA_HOME%\include" /I"%JAVA_HOME%\include\win32" ^
    /LD jvmtikiller_native.cpp classfile_access.cpp /Fe:native\jvmtikiller.dll ^
    /link /MACHINE:X64 gdi32.lib msimg32.lib user32.lib windowscodecs.lib ole32.lib d3d11.lib dxgi.lib dcomp.lib d3dcompiler.lib
exit /b %errorlevel%
