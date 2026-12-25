Section "Uninstall"
  SetRegView 64
  SetShellVarContext current
  ; Remove only the installed files listed at package build time.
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
