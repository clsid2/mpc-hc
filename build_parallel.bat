@ECHO OFF
REM (C) 2026 see Authors.txt
REM
REM This file is part of MPC-HC.
REM
REM MPC-HC is free software; you can redistribute it and/or modify
REM it under the terms of the GNU General Public License as published by
REM the Free Software Foundation; either version 3 of the License, or
REM (at your option) any later version.
REM
REM MPC-HC is distributed in the hope that it will be useful,
REM but WITHOUT ANY WARRANTY; without even the implied warranty of
REM MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
REM GNU General Public License for more details.
REM
REM You should have received a copy of the GNU General Public License
REM along with this program.  If not, see <http://www.gnu.org/licenses/>.


REM Does what build.bat does, but builds LAV Filters in the background at the same time as the
REM rest instead of first, which makes a cold build quicker. It takes build.bat's switches.
REM Anything that doesn't build LAV Filters (Lite, NoLAV, Filters, Resources and so on) is handed
REM to build.bat as it is. LAV Filters' output goes to bin\logs\lavfilters_<config>_<platform>.log.
REM Packages, Installer and 7z are made once both builds have finished.

SETLOCAL EnableDelayedExpansion
IF "%~1" == ":SubLAVJob" GOTO SubLAVJob

SET "FILE_DIR=%~dp0"
SET "COMMON=%FILE_DIR%common.bat"

SET ARG=/%*
SET ARG=%ARG:/=%
SET ARG=%ARG:-=%
SET ARGB=0
SET ARGBC=0
SET ARGC=0
SET ARGPL=0
SET INPUT=0
SET VALID=0
SET "PKG="
SET "FLAGS="
REM build.bat is called from here and reads its own variables from the environment, so these
REM have names of their own.
FOR %%V IN (TYPE PLAT CONFIG CFG NO_INST NO_ZIP NO_LAV INST ZIP CLEAN) DO SET "BP_%%V="

IF /I "%ARG%" == "?" GOTO Delegate

REM The same switches as build.bat. The ones that leave LAV Filters out go to build.bat directly.
FOR %%G IN (%ARG%) DO (
  IF /I "%%G" == "help"         GOTO Delegate
  IF /I "%%G" == "GetVersion"   GOTO Delegate
  IF /I "%%G" == "Build"        SET "BP_TYPE=Build"      & SET /A ARGB+=1
  IF /I "%%G" == "Clean"        SET "BP_TYPE=Clean"      & SET /A ARGB+=1  & SET "BP_NO_INST=True" & SET "BP_NO_ZIP=True" & SET "BP_NO_LAV=True"
  IF /I "%%G" == "Rebuild"      SET "BP_TYPE=Rebuild"    & SET /A ARGB+=1  & SET "BP_NO_LAV=True"
  IF /I "%%G" == "Both"         SET "BP_PLAT=Both"       & SET /A ARGPL+=1
  IF /I "%%G" == "Win32"        SET "BP_PLAT=Win32"      & SET /A ARGPL+=1
  IF /I "%%G" == "x86"          SET "BP_PLAT=Win32"      & SET /A ARGPL+=1
  IF /I "%%G" == "x64"          SET "BP_PLAT=x64"        & SET /A ARGPL+=1
  IF /I "%%G" == "All"          SET "BP_CONFIG=All"      & SET /A ARGC+=1
  IF /I "%%G" == "Main"         SET "BP_CONFIG=Main"     & SET /A ARGC+=1  & SET "BP_NO_INST=True" & SET "BP_NO_ZIP=True"
  IF /I "%%G" == "MPCHC"        SET "BP_CONFIG=MPCHC"    & SET /A ARGC+=1
  IF /I "%%G" == "Filters"      GOTO Delegate
  IF /I "%%G" == "Filter"       GOTO Delegate
  IF /I "%%G" == "API"          GOTO Delegate
  IF /I "%%G" == "Resources"    GOTO Delegate
  IF /I "%%G" == "MPCIconLib"   GOTO Delegate
  IF /I "%%G" == "IconLib"      GOTO Delegate
  IF /I "%%G" == "Translations" GOTO Delegate
  IF /I "%%G" == "Lite"         GOTO Delegate
  IF /I "%%G" == "NoLAV"        GOTO Delegate
  IF /I "%%G" == "Debug"        SET "BP_CFG=Debug"       & SET /A ARGBC+=1 & SET "BP_NO_INST=True"
  IF /I "%%G" == "Release"      SET "BP_CFG=Release"     & SET /A ARGBC+=1
  IF /I "%%G" == "Packages"     SET "PKG=!PKG! %%G"      & SET /A VALID+=1 & SET "BP_INST=True" & SET "BP_ZIP=True"
  IF /I "%%G" == "Installer"    SET "PKG=!PKG! %%G"      & SET /A VALID+=1 & SET "BP_INST=True"
  IF /I "%%G" == "7z"           SET "PKG=!PKG! %%G"      & SET /A VALID+=1 & SET "BP_ZIP=True"
  IF /I "%%G" == "LAVFilters"   SET "BP_CLEAN=LAVFilters" & SET /A VALID+=1
  IF /I "%%G" == "Silent"       SET "FLAGS=!FLAGS! %%G"  & SET /A VALID+=1 & SET "SILENT=True"
  IF /I "%%G" == "Nocolors"     SET "FLAGS=!FLAGS! %%G"  & SET /A VALID+=1 & SET "NOCOLORS=True"
  IF /I "%%G" == "Analyze"      SET "FLAGS=!FLAGS! %%G"  & SET /A VALID+=1
)

REM Anything build.bat would refuse goes to it too, so that it reports the error.
FOR %%G IN (%*) DO SET /A INPUT+=1
SET /A VALID+=%ARGB%+%ARGPL%+%ARGC%+%ARGBC%
IF %VALID% NEQ %INPUT% GOTO Delegate

IF %ARGB%    GTR 1 (GOTO Delegate) ELSE IF %ARGB% == 0    (SET "BP_TYPE=Build")
IF %ARGPL%   GTR 1 (GOTO Delegate) ELSE IF %ARGPL% == 0   (SET "BP_PLAT=Both")
IF %ARGC%    GTR 1 (GOTO Delegate) ELSE IF %ARGC% == 0    (SET "BP_CONFIG=MPCHC")
IF %ARGBC%   GTR 1 (GOTO Delegate) ELSE IF %ARGBC% == 0   (SET "BP_CFG=Release")

IF /I "%BP_INST%" == "True"         IF "%BP_NO_INST%" == "True" GOTO Delegate
IF /I "%BP_ZIP%" == "True"          IF "%BP_NO_ZIP%" == "True"  GOTO Delegate
IF /I "%BP_CLEAN%" == "LAVFilters"  IF "%BP_NO_LAV%" == "True"  GOTO Delegate

PUSHD "%FILE_DIR%"
IF NOT EXIST "bin\logs" MD "bin\logs"
SET "LAV_LOG=%FILE_DIR%bin\logs\lavfilters_%BP_CFG%_%BP_PLAT%"
IF EXIST "%LAV_LOG%.status" DEL "%LAV_LOG%.status"
IF NOT DEFINED BP_CLEAN SET "BP_CLEAN=-"

START "LAV Filters" /B cmd /c ""%FILE_DIR%build_parallel.bat" :SubLAVJob %BP_TYPE% %BP_PLAT% %BP_CFG% %BP_CLEAN%"
ECHO LAV Filters %BP_CFG% %BP_PLAT% is building in the background, see %LAV_LOG%.log

REM Packages, Installer and 7z need LAV Filters, so they wait for the second build.bat below.
CALL "%FILE_DIR%build.bat" %BP_TYPE% %BP_PLAT% %BP_CONFIG% %BP_CFG% NoLAV%FLAGS%
SET "MPC_EXIT=%ERRORLEVEL%"

IF NOT EXIST "%LAV_LOG%.status" ECHO Waiting for LAV Filters %BP_CFG% %BP_PLAT%, see %LAV_LOG%.log
:WaitLAV
IF NOT EXIST "%LAV_LOG%.status" (
  PING -n 3 127.0.0.1 >NUL
  GOTO WaitLAV
)
SET /P LAV_EXIT=<"%LAV_LOG%.status"
DEL "%LAV_LOG%.status"

IF "%LAV_EXIT%" NEQ "0" (
  CALL "%COMMON%" :SubMsg "ERROR" "LAV Filters %BP_CFG% %BP_PLAT% - Compilation failed, see %LAV_LOG%.log"
  POPD & EXIT /B 1
)
CALL "%COMMON%" :SubMsg "INFO" "LAV Filters %BP_CFG% %BP_PLAT% compiled successfully"
IF "%MPC_EXIT%" NEQ "0" POPD & EXIT /B 1

IF DEFINED PKG (
  CALL "%FILE_DIR%build.bat" Build %BP_PLAT% %BP_CONFIG% %BP_CFG% NoLAV%PKG%%FLAGS%
  IF !ERRORLEVEL! NEQ 0 POPD & EXIT /B 1
)
POPD
EXIT /B 0


:Delegate
CALL "%~dp0build.bat" %*
EXIT /B %ERRORLEVEL%


:SubLAVJob
REM The background process. %2 is the target, %3 the platform, %4 the configuration, and %5 is
REM LAVFilters to clean LAV Filters first. The status file appears only when the build has
REM finished, holding its exit code.
SET "LAV_LOG=%~dp0bin\logs\lavfilters_%~4_%~3"
SET "LAV_BAT=%~dp0src\thirdparty\LAVFilters\build_lavfilters.bat"
SET "LAV_EXIT=0"
IF EXIST "%LAV_LOG%.log" DEL "%LAV_LOG%.log"
IF /I "%~5" == "LAVFilters" (
  CALL "%LAV_BAT%" Clean %~3 %~4 Silent Nocolors >>"%LAV_LOG%.log" 2>&1
  IF !ERRORLEVEL! NEQ 0 SET "LAV_EXIT=1"
)
IF "%LAV_EXIT%" == "0" (
  CALL "%LAV_BAT%" %~2 %~3 %~4 Silent Nocolors >>"%LAV_LOG%.log" 2>&1
  IF !ERRORLEVEL! NEQ 0 SET "LAV_EXIT=1"
)
>"%LAV_LOG%.status.tmp" ECHO %LAV_EXIT%
MOVE /Y "%LAV_LOG%.status.tmp" "%LAV_LOG%.status" >NUL
EXIT /B
