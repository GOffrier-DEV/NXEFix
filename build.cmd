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
rem The lookup at xboxunity.net with BearSSL, a module of the dash's memory for the time it takes
set "BEAR=deps\lib360disc\deps\bearssl"
if not exist build\bear mkdir build\bear
if exist build\bear.lib goto bear
(for /r "%BEAR%\src" %%f in (*.c) do @echo "%%f") > build\bear.rsp
"%BIN%\cl.exe" /nologo /MP /c /O1 /W0 /D NDEBUG /D _XBOX /Dinline=__inline /DBR_64=0 /DBR_USE_UNIX_TIME=0 /DBR_USE_WIN32_TIME=0 /DBR_USE_URANDOM=0 /DBR_USE_WIN32_RAND=0 /GF /Gy /GS- /I"%BEAR%\inc" /I"%BEAR%\src" /Fobuild\bear\ @build\bear.rsp || exit /b 1
"%BIN%\lib.exe" /nologo /out:build\bear.lib build\bear\*.obj || exit /b 1
:bear
"%BIN%\cl.exe" /nologo /c /W3 /O1 /Ob1 /Oi /D NDEBUG /D _XBOX /D inline=__inline /D BR_64=0 /I"%BEAR%\inc" /GF /Gy /GS- /GR- /Fobuild\ unity.cpp || exit /b 1
"%BIN%\link.exe" /nologo /dll /MAP /PDBALTPATH:%%_PDB%% /XEX:NO /ENTRY:DllMain /NODEFAULTLIB /OPT:REF /OPT:ICF /ALIGN:128,4096 /IGNORE:4089 /EXPORT:UnityLookup,@1,NONAME /OUT:build\unity.exe /IMPLIB:build\unity.lib build\unity.obj build\bear.lib xboxkrnl.lib xapilib.lib libcmt.lib || exit /b 1
"%BIN%\imagexex.exe" /nologo /config:unity.xml /out:build\unity.xex build\unity.exe || exit /b 1
