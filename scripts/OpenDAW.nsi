Unicode true
!include "MUI2.nsh"
!include "x64.nsh"
!include "OpenDAWUpdateRun.nsh"
!ifndef Stage
!error "Pass /DStage=verified release directory"
!endif
!ifndef Output
!error "Pass /DOutput=setup executable path"
!endif
!ifndef UninstallManifest
!error "Pass /DUninstallManifest=file with explicit package-owned deletes"
!endif
!ifndef ProductVersion
!error "Pass /DProductVersion=version from OpenDAWVersion.cmake"
!endif
Name "OpenDAW"
OutFile "${Output}"
InstallDir "$LOCALAPPDATA\Programs\OpenDAW"
InstallDirRegKey HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\OpenDAW" "InstallLocation"
RequestExecutionLevel user
ShowInstDetails show
SetCompressor /SOLID lzma
VIProductVersion "${ProductVersion}.0"
VIAddVersionKey /LANG=1033 "ProductName" "OpenDAW"
VIAddVersionKey /LANG=1033 "ProductVersion" "${ProductVersion}"
VIAddVersionKey /LANG=1033 "FileDescription" "OpenDAW Setup"
VIAddVersionKey /LANG=1033 "FileVersion" "${ProductVersion}"
VIAddVersionKey /LANG=1033 "LegalCopyright" "OpenDAW contributors"
!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_DIRECTORY
!ifdef FinalRelease
  !insertmacro MUI_PAGE_COMPONENTS
!endif
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!ifdef FinalRelease
  !insertmacro MUI_LANGUAGE "German"
!else
  !insertmacro MUI_LANGUAGE "English"
  !insertmacro MUI_LANGUAGE "German"
!endif
Function .onInit
  ${IfNot} ${RunningX64}
    !ifdef FinalRelease
      MessageBox MB_ICONSTOP "OpenDAW benötigt Windows x64."
    !else
      MessageBox MB_ICONSTOP "OpenDAW requires Windows x64."
    !endif
    Abort
  ${EndIf}
  SetRegView 64
  SetShellVarContext current
FunctionEnd
Section "OpenDAW"
  !ifdef FinalRelease
    SectionIn RO
  !endif
  IfFileExists "$INSTDIR\BUILD_INFO.json" update_existing
  IfFileExists "$INSTDIR\OpenDAW.exe" unknown_existing
  IfFileExists "$INSTDIR\OpenDAW-MCP-Server.exe" unknown_existing
  IfFileExists "$INSTDIR\OpenDAWPluginScanner.exe" unknown_existing
  IfFileExists "$INSTDIR\OpenDAW-Cluster-Worker.exe" unknown_existing
  IfFileExists "$INSTDIR\OpenDAW-Cluster-Compute.exe" unknown_existing
  SetOutPath "$INSTDIR"
  File /r "${Stage}\*.*"
  Goto install_registration
unknown_existing:
  !ifdef FinalRelease
    MessageBox MB_ICONSTOP "Der Ordner enthält eine OpenDAW-Installation ohne Paketmanifest. Wähle einen neuen Ordner." /SD IDOK
  !else
    MessageBox MB_ICONSTOP "This folder contains an OpenDAW installation with no package manifest. Choose a new folder." /SD IDOK
  !endif
  SetErrorLevel 1
  Abort
update_existing:
  !insertmacro RunOpenDAWUpdate '-SetupRoot "$INSTDIR"'
install_registration:
  SetOutPath "$INSTDIR"
  WriteUninstaller "$INSTDIR\Uninstall.exe"
  CreateDirectory "$SMPROGRAMS\OpenDAW"
  CreateShortcut "$SMPROGRAMS\OpenDAW\OpenDAW.lnk" "$INSTDIR\Start-OpenDAW.cmd" "" "$INSTDIR\OpenDAW.exe"
  CreateShortcut "$SMPROGRAMS\OpenDAW\Uninstall.lnk" "$INSTDIR\Uninstall.exe"
  !ifndef FinalRelease
  ; Preserve any pre-existing user shortcut. Remove only the link we created.
  IfFileExists "$DESKTOP\OpenDAW.lnk" desktop_done
  CreateShortcut "$DESKTOP\OpenDAW.lnk" "$INSTDIR\Start-OpenDAW.cmd" "" "$INSTDIR\OpenDAW.exe"
  WriteRegDWORD HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\OpenDAW" "OwnDesktopShortcut" 1
desktop_done:
  !endif
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\OpenDAW" "DisplayName" "OpenDAW"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\OpenDAW" "DisplayVersion" "${ProductVersion}"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\OpenDAW" "UninstallString" '$\"$INSTDIR\Uninstall.exe$\"'
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\OpenDAW" "InstallLocation" "$INSTDIR"
  WriteRegDWORD HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\OpenDAW" "NoModify" 1
  WriteRegDWORD HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\OpenDAW" "NoRepair" 1
SectionEnd
!ifdef FinalRelease
Section /o "Desktopverknüpfung"
  ; Leave a link created by the user or a different installation in place.
  IfFileExists "$DESKTOP\OpenDAW.lnk" desktop_done
  ClearErrors
  CreateShortcut "$DESKTOP\OpenDAW.lnk" "$INSTDIR\Start-OpenDAW.cmd" "" "$INSTDIR\OpenDAW.exe"
  IfErrors desktop_done
  WriteRegDWORD HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\OpenDAW" "OwnDesktopShortcut" 1
desktop_done:
SectionEnd
!endif
!include "OpenDAWUninstall.nsh"
