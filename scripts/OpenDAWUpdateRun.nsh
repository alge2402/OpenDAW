!include "FileFunc.nsh"

!macro RunOpenDAWUpdate setupArg
  InitPluginsDir
  SetOutPath "$PLUGINSDIR\payload"
  File /r "${Stage}\*.*"
  SetOutPath "$PLUGINSDIR"
  File "${UpdateScript}"
  File "${ProcessScript}"
  StrCpy $4 ""
  !ifdef GenerateUpdateUninstaller
    ClearErrors
    WriteUninstaller "$PLUGINSDIR\Uninstall.exe"
    ${If} ${Errors}
      MessageBox MB_ICONSTOP "OpenDAW could not prepare the new uninstaller." /SD IDOK
      SetErrorLevel 1
      Abort
    ${EndIf}
    StrCpy $4 '-Uninstaller "$PLUGINSDIR\Uninstall.exe"'
  !endif
  SetOutPath "$PLUGINSDIR\payload"
  StrCpy $2 ""
  IfSilent +2 0
    StrCpy $2 "-Interactive"
  ${GetParameters} $1
  ClearErrors
  ${GetOptions} $1 "/CLOSEOPENDAW" $0
  IfErrors +2 0
    StrCpy $2 "$2 -Consent"
  ${DisableX64FSRedirection}
  nsExec::ExecToLog '"$SYSDIR\WindowsPowerShell\v1.0\powershell.exe" -NoLogo -NoProfile -NonInteractive -ExecutionPolicy Bypass -File "$PLUGINSDIR\update-windows.ps1" -Payload "$PLUGINSDIR\payload" -FromVersion "${FromVersion}" -ToVersion "${ProductVersion}" -ErrorFile "$PLUGINSDIR\update-error.txt" $2 $4 ${setupArg}'
  Pop $0
  ${EnableX64FSRedirection}
  ${If} $0 != "0"
    StrCpy $2 ""
    IfFileExists "$PLUGINSDIR\update-error.txt" 0 +4
      FileOpen $1 "$PLUGINSDIR\update-error.txt" r
      FileReadUTF16LE $1 $2
      FileClose $1
    MessageBox MB_ICONSTOP "OpenDAW could not be updated.$\r$\n$2$\r$\nSee %LOCALAPPDATA%\OpenDAW\Updates for details." /SD IDOK
    SetErrorLevel 1
    Abort
  ${EndIf}
!macroend
