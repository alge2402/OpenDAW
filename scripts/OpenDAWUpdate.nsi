Unicode true
!include "x64.nsh"
!ifdef UninstallManifest
  !define GenerateUpdateUninstaller
!endif
!include "OpenDAWUpdateRun.nsh"
Name "OpenDAW Update ${FromVersion} to ${ProductVersion}"
OutFile "${Output}"
InstallDir ""
RequestExecutionLevel user
ShowInstDetails show
SetCompressor /SOLID lzma
VIProductVersion "${ProductVersion}.0"
VIAddVersionKey /LANG=1033 "ProductName" "OpenDAW"
VIAddVersionKey /LANG=1033 "ProductVersion" "${ProductVersion}"
VIAddVersionKey /LANG=1033 "FileVersion" "${ProductVersion}"
VIAddVersionKey /LANG=1033 "FileDescription" "OpenDAW Update"
VIAddVersionKey /LANG=1033 "LegalCopyright" "OpenDAW contributors"
Page instfiles
!ifdef GenerateUpdateUninstaller
  UninstPage uninstConfirm
  UninstPage instfiles
!endif

Section
  ${IfNot} ${RunningX64}
    MessageBox MB_ICONSTOP "OpenDAW requires Windows x64." /SD IDOK
    SetErrorLevel 1
    Abort
  ${EndIf}
  StrCpy $3 ""
  ${If} $INSTDIR != ""
    StrCpy $3 '-TargetRoot "$INSTDIR"'
  ${EndIf}
  !insertmacro RunOpenDAWUpdate "$3"
  SetRegView 64
  StrCpy $1 "$INSTDIR"
  ${If} $1 == ""
    ReadRegStr $1 HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\OpenDAW" "InstallLocation"
  ${EndIf}
  MessageBox MB_YESNO|MB_ICONINFORMATION "OpenDAW ${ProductVersion} is ready. Start OpenDAW now?" /SD IDNO IDNO skip_launch
    ExecShell "open" "$1\Start-OpenDAW.cmd"
  skip_launch:
SectionEnd
!ifdef GenerateUpdateUninstaller
  !include "OpenDAWUninstall.nsh"
!endif
