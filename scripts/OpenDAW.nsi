Unicode true
!include "MUI2.nsh"
!include "x64.nsh"
!ifndef Stage
!error "Pass /DStage=verified release directory"
!endif
!ifndef Output
!error "Pass /DOutput=setup executable path"
!endif
!ifndef UninstallManifest
!error "Pass /DUninstallManifest=file with explicit package-owned deletes"
!endif
Name "OpenDAW"
OutFile "${Output}"
InstallDir "$LOCALAPPDATA\Programs\OpenDAW"
RequestExecutionLevel user
SetCompressor /SOLID lzma
VIProductVersion "1.0.0.0"
VIAddVersionKey /LANG=1033 "ProductName" "OpenDAW"
VIAddVersionKey /LANG=1033 "ProductVersion" "1.0.0"
VIAddVersionKey /LANG=1033 "FileDescription" "OpenDAW Setup"
VIAddVersionKey /LANG=1033 "FileVersion" "1.0.0"
VIAddVersionKey /LANG=1033 "LegalCopyright" "OpenDAW contributors"
!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "English"
!insertmacro MUI_LANGUAGE "German"
Function .onInit
  ${IfNot} ${RunningX64}
    MessageBox MB_ICONSTOP "OpenDAW requires Windows x64."
    Abort
  ${EndIf}
  SetRegView 64
  SetShellVarContext current
FunctionEnd
Section "OpenDAW"
  SetOutPath "$INSTDIR"
  File /r "${Stage}\*.*"
  WriteUninstaller "$INSTDIR\Uninstall.exe"
  CreateDirectory "$SMPROGRAMS\OpenDAW"
  CreateShortcut "$SMPROGRAMS\OpenDAW\OpenDAW.lnk" "$INSTDIR\Start-OpenDAW.cmd" "" "$INSTDIR\OpenDAW.exe"
  CreateShortcut "$SMPROGRAMS\OpenDAW\Uninstall.lnk" "$INSTDIR\Uninstall.exe"
  ; Preserve any pre-existing user shortcut. Remove only the link we created.
  IfFileExists "$DESKTOP\OpenDAW.lnk" desktop_done
  CreateShortcut "$DESKTOP\OpenDAW.lnk" "$INSTDIR\Start-OpenDAW.cmd" "" "$INSTDIR\OpenDAW.exe"
  WriteRegDWORD HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\OpenDAW" "OwnDesktopShortcut" 1
desktop_done:
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\OpenDAW" "DisplayName" "OpenDAW"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\OpenDAW" "DisplayVersion" "1.0.0"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\OpenDAW" "UninstallString" '$\"$INSTDIR\Uninstall.exe$\"'
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\OpenDAW" "InstallLocation" "$INSTDIR"
  WriteRegDWORD HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\OpenDAW" "NoModify" 1
  WriteRegDWORD HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\OpenDAW" "NoRepair" 1
SectionEnd
Section "Uninstall"
  SetRegView 64
  SetShellVarContext current
  ; Never recursively remove an installation or any user/profile directory.
  !include "${UninstallManifest}"
  Delete "$SMPROGRAMS\OpenDAW\OpenDAW.lnk"
  Delete "$SMPROGRAMS\OpenDAW\Uninstall.lnk"
  RMDir "$SMPROGRAMS\OpenDAW"
  ReadRegDWORD $0 HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\OpenDAW" "OwnDesktopShortcut"
  StrCmp $0 1 0 desktop_preserved
  Delete "$DESKTOP\OpenDAW.lnk"
desktop_preserved:
  DeleteRegKey HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\OpenDAW"
  Delete "$INSTDIR\Uninstall.exe"
  RMDir "$INSTDIR"
SectionEnd
