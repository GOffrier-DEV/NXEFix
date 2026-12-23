@echo off
setlocal
cd /d "%~dp0"
if not exist build mkdir build
set "INCLUDE=%XEDK%\include\xbox"
set "LIB=%XEDK%\lib\xbox"
set "BIN=%XEDK%\bin\win32"

"%BIN%\cl.exe" /nologo /c /W3 /O1 /Ob1 /Oi /D NDEBUG /D _XBOX /GF /Gy /GS- /GR- /Fobuild\ nxefix.cpp ftp.cpp dashftp.cpp notifylog.cpp packages.cpp music.cpp library.cpp guide.cpp tags.cpp tagedit.cpp cdinfo.cpp cdrip.cpp codec\compat.cpp || exit /b 1
"%BIN%\cl.exe" /nologo /c /W3 /O2 /Ob2 /Oi /D NDEBUG /D _XBOX /GF /Gy /GS- /GR- /Fobuild\ lzx.cpp || exit /b 1
"%BIN%\link.exe" /nologo /dll /MAP /PDBALTPATH:%%_PDB%% /XEX:NO /ENTRY:DllMain /NODEFAULTLIB /OPT:REF /OPT:ICF /ALIGN:128,4096 /IGNORE:4089 /OUT:build\NXEfix.exe /IMPLIB:build\NXEfix.lib build\nxefix.obj build\ftp.obj build\dashftp.obj build\notifylog.obj build\packages.obj build\music.obj build\library.obj build\guide.obj build\tags.obj build\tagedit.obj build\cdinfo.obj build\cdrip.obj build\compat.obj codec\obj\*.obj build\lzx.obj xboxkrnl.lib xapilib.lib xnet.lib libcmt.lib || exit /b 1
"%BIN%\imagexex.exe" /nologo /config:xex.xml /out:build\NXEfix.xex build\NXEfix.exe || exit /b 1

rem The Rip CD pages, a module of the dash's memory
"%BIN%\cl.exe" /nologo /c /W3 /O1 /Ob1 /Oi /D NDEBUG /D _XBOX /GF /Gy /GS- /GR- /Fobuild\ ripcd.cpp || exit /b 1
"%BIN%\link.exe" /nologo /dll /MAP /PDBALTPATH:%%_PDB%% /XEX:NO /ENTRY:DllMain /NODEFAULTLIB /OPT:REF /OPT:ICF /ALIGN:128,4096 /IGNORE:4089 /EXPORT:RipCdPages,@1,NONAME /OUT:build\ripcd.exe /IMPLIB:build\ripcd.lib build\ripcd.obj xboxkrnl.lib xapilib.lib libcmt.lib || exit /b 1
"%BIN%\imagexex.exe" /nologo /config:ripcd.xml /out:build\ripcd.xex build\ripcd.exe || exit /b 1
