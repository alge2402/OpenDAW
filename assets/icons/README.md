# OpenDAW application icons

The supplied original `Leuchtendes Musik- und Waveform-Icon.png`,
`OpenDAW_macOS.icns` and all files under `OpenDAW_Linux_Icons/` remain unchanged.

`OpenDAW.ico` is a mechanical resize/conversion of the original PNG, containing
16, 24, 32, 48, 64, 128 and 256 pixel PNG frames at 32 bits per pixel. No cropping,
background removal, recolouring, sharpening or redesign is applied. The original
PNG is RGB, so its existing background is preserved as opaque pixels.

Regenerate on Windows with PowerShell and the built-in System.Drawing library:

```powershell
./scripts/generate-windows-icon.ps1
```

The ICO is checked in as a source asset; application builds do not require Python,
Pillow or an image converter. Integration and actual validation results are in
[docs/ICONS.md](../../docs/ICONS.md).
