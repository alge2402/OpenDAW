# 01 Installation

[Previous](README.md) · [Contents](README.md) · [Next](02-getting-started.md) · [Deutsch](../de/01-installation.md)

## Packages and requirements

| Platform | Verified environment and launcher |
| --- | --- |
| Windows x64 | Native x64 build with Microsoft Visual C++ and bundled runtime DLLs. Windows audio was tested with WASAPI. Launch with `Start-OpenDAW.cmd` or the Start menu shortcut. |
| Linux x64 | Native build on Ubuntu 24.04 with GCC 13 and glibc 2.39. The DEB declares dependencies including ALSA, X11, OpenGL, FreeType, and Fontconfig. Launch with `opendaw` or from the applications menu. |

The editor needs a graphical session. Select an audio device provided by your operating system. Your own VST3 plugins must match the operating system and x64 architecture. **OPEN:** Older Windows versions and Linux distributions outside the verified environment have not been systematically qualified for these packages.

## Windows Setup.exe

1. Check the SHA-256 digest against the list supplied with the download. The Setup.exe is unsigned.
2. Close OpenDAW and run `OpenDAW-1.0.0-Windows-x64-Setup.exe`. Setup runs in the current user's context. The default destination is `%LOCALAPPDATA%\Programs\OpenDAW`.
3. Start **OpenDAW** from the Start menu. In the install folder, the manuals are at `docs\manual\de\README.html` and `docs\manual\en\README.html`.
4. To update, back up your projects, media, and profile, close OpenDAW, and install the setup into the same OpenDAW directory. When moving from an older candidate, open a project copy first.
5. Uninstall through **Installed apps** or `Uninstall.exe`. The uninstaller removes package files and their shortcuts. Manage personal projects and the user profile separately.

```powershell
Get-FileHash -Algorithm SHA256 .\OpenDAW-1.0.0-Windows-x64-Setup.exe
```

## Linux DEB

Open a terminal in your download directory. APT installs the declared dependencies and requests administrator privileges when required.

```sh
sha256sum OpenDAW-1.0.0-Linux-x64.deb
sudo apt install ./OpenDAW-1.0.0-Linux-x64.deb
opendaw
```

The application is installed in `/opt/opendaw` and the manuals are in `/opt/opendaw/docs/manual`. The launcher is also available in the application menu. For a new DEB with the same package version, add `--reinstall` to the `apt install` command. Previous candidates with a separate identity can coexist. Check your migrated projects and preferences in OpenDAW 1.0.0 before removing the earlier candidate.

```sh
sudo apt remove opendaw
```

## Profile and version check

The launchers use `%APPDATA%\OpenDAW` on Windows and `$XDG_CONFIG_HOME/OpenDAW` or `~/.config/OpenDAW` on Ubuntu. Check the product version in **Help → About OpenDAW**.

[Previous](README.md) · [Contents](README.md) · [Next](02-getting-started.md) · [Deutsch](../de/01-installation.md)
