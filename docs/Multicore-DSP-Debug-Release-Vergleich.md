# OpenDAW 1.0.1 · Vergleich von Windows x64 Debug und Release

Beide Build-Konfigurationen stammen aus dem Quellcodeexport `OpenDAW-1.0.1-Quellcode-512f25c`. Das Quellenmanifest hat SHA-256 `e9256e96d86ec0750be123c88c99d00f08520c5f082c8f74d220ff2a440bd809`. Die Builds verwendeten Visual Studio 18 Insiders, MSVC 19.52.37035.0, CMake 4.3.1-msvc1 und Ninja. Debug enthält seine Assertions und Diagnosefunktionen. [Quellenmanifest](../out/qa/dsp-h/source-manifest.json) · [Build-Metadaten für alle EXE und DLL](../out/qa/dsp-h/build-metadata.json)

Die vorhandene Debug-Buildregel kompiliert ausgewählte Echtzeitquellen mit `/O2 /Ob2` und entfernt dort die mit `/O2` inkompatiblen MSVC-Laufzeitprüfungen `/RTC`. Debug-ABI, Symbole und Assertions folgen der unveränderten Buildkonfiguration. Das Dateiversionsfeld des Testbuilds lautet 1.0.1. [Debug-DSP-Regel](../cmake/RealtimeDebugDsp.cmake)

| Konfiguration | Letzter Schreibzeitpunkt, UTC | Build-ID als SHA-256 von `OpenDAW.exe` |
|---|---|---|
| Debug x64 | 2026-12-19 06:42:02 | `22a89e54dcba5f610fef3631d38a56d29959fee8f81b250d31599e6b9692d1e6` |
| Release x64 | 2026-12-19 06:52:19 | `d32f19642a54cf9a8925d22b4c0de8e3bf3e9b9618f4b71d3c83a3f712d3bca9` |

Die normalen Testbuilds liegen jeweils mit MCP-Server, Plugin-Scanner, Cluster Compute, LAME-Encoder und Lokalisierungen im zugehörigen Ausgabeverzeichnis. Die QA-Launcher für Signalgraph und Leistungsdaten sind getrennt. Ihre Herkunftsdateien nennen die Build-ID des normalen Programms sowie die separat gelinkten Testobjekte. [Debug-Testbuild](../out/qa/dsp-h/delivery-debug) · [Release-Testbuild](../out/qa/dsp-h/delivery-release) · [Debug-QA-Herkunft](../out/qa/dsp-h/probe-debug/provenance.json) · [Release-QA-Herkunft](../out/qa/dsp-h/probe-release/provenance.json)

Die Konfiguration wird aus einer x64 Developer PowerShell im Projektstamm erstellt. Für den Offline-Build kann CMake dieselbe verifizierte JUCE-Quelle über `FETCHCONTENT_SOURCE_DIR_JUCE` in beiden Konfigurationen verwenden. CMake-Cache und Buildprotokoll halten den tatsächlichen Pfad jeder Konfiguration fest. Die Build-ID kennzeichnet das ausgelieferte Binärartefakt. Erneutes Linken kann Zeitstempel und damit den EXE-Hash verändern.

```powershell
$qaPhaseH = Join-Path (Get-Location) 'out/qa/dsp-h'
$phaseHJuce = Join-Path $qaPhaseH 'deps/JUCE-a74b024c188339fdfe07b73088e6f6961ff66709'
$phaseHRuntime = Join-Path $qaPhaseH 'runtime.cmake'
foreach ($configuration in @('Debug', 'Release')) {
    $buildDir = 'out/build/x64-' + $configuration.ToLowerInvariant()
    $phaseHOptions = @(
        "-DCMAKE_BUILD_TYPE=$configuration"
        '-DBUILD_TESTING=ON'
        '-DOPENDAW_ENABLE_GUI_SMOKE_TEST=ON'
        '-DCMAKE_EXPORT_COMPILE_COMMANDS=ON'
        "-DCMAKE_PROJECT_OpenDAW_INCLUDE=$phaseHRuntime"
        "-DFETCHCONTENT_SOURCE_DIR_JUCE=$phaseHJuce"
    )
    cmake -S . -B $buildDir -G Ninja @phaseHOptions
    cmake --build $buildDir
}
```

[Debug-Buildprotokoll](../out/qa/dsp-h/build-debug.log) · [Release-Buildprotokoll](../out/qa/dsp-h/build-release.log) · [QA-Ausgabeprofil](../out/qa/dsp-h/runtime.cmake)

## Regressionsauswahl

Die Regression lief mit `CTest -j 1` über dieselben 222 Testnamen aus dem vollständigen G.2-JUnit-Ergebnis. `regression.py` prüfte die exakte Namensmenge und die SHA-256 der erfassten Testbinärdateien vor und nach jedem Lauf. Windows-Profile, temporäre Dateien und Bridge-Kanäle waren für beide Konfigurationen getrennt. Das Hostprotokoll erfasst die Last des parallelen Release-Dauertests. [Testauswahl](../out/qa/dsp-h/regression.py) · [Debug-Protokoll](../out/qa/dsp-h/regression-debug/console.log) · [Release-Protokoll](../out/qa/dsp-h/regression-release/console.log) · [Zeitprotokoll](../out/qa/dsp-h/host-activity.log)

## Leistungsurteil

Die Pilotwerte nutzten verschiedene Projekte und eignen sich für Funktionsnachweise der Messung. Debug spielte A-8 mit P99 0,645 ms in SERIAL und 0,691 ms in AUTO. Release spielte F-32 mit P99 3,494 ms in AUTO, vier aktiven Workern und messbarem Gerätepegel. Der direkte Konfigurationsvergleich erfordert dasselbe Projekt, denselben Modus und dieselben Geräteeinstellungen. Die CSV führt die Messwerte für beide Konfigurationen. [Benchmarkmatrix](Multicore-DSP-Benchmarkmatrix.csv)

<!-- phase-h-results-start -->
## Gemessene Regression und vergleichbare Kapazitätsläufe

| Build | Bestanden | Gesamt | Fehlgeschlagen | Übersprungen | Nachweis |
| --- | --- | --- | --- | --- | --- |
| Debug | 222 | 222 | 0 | 0 | [JUnit](../out/qa/dsp-h/regression-debug/results.xml) |
| Release | 222 | 222 | 0 | 0 | [JUnit](../out/qa/dsp-h/regression-release/results.xml) |

| Projekt | Debug P99, µs | Debug Status | Release P99, µs | Release Status | Debug MiB | Release MiB |
| --- | --- | --- | --- | --- | --- | --- |
| A-8 | 655 | COMPLETED | 471 | COMPLETED | 103,9 | 91,3 |
| A-16 | 1111 | COMPLETED | 826 | COMPLETED | 103,7 | 91,9 |
| A-32 | 1901 | COMPLETED | 1171 | COMPLETED | 106,2 | 93,6 |
| A-64 | 4165 | COMPLETED | 2542 | COMPLETED | 109,7 | 95,7 |
| A-128 | 6148 | COMPLETED | 4011 | COMPLETED | 115,5 | 100,2 |
| A-256 | 10462 | CALLBACK_OVERRUN | 7719 | COMPLETED | 128,5 | 108,7 |
| B-8 | 2094 | COMPLETED | 827 | COMPLETED | 106,1 | 94,4 |
| B-16 | 3368 | COMPLETED | 1202 | COMPLETED | 109,2 | 97,3 |
| C-8 | 3501 | COMPLETED | 2748 | COMPLETED | 1212,0 | 1199,1 |
| C-16 | 5676 | COMPLETED | 5195 | COMPLETED | 1213,1 | 1200,9 |
| D-8 | 2246 | COMPLETED | 1907 | COMPLETED | 191,7 | 150,6 |
| D-16 | 3854 | COMPLETED | 2997 | COMPLETED | 280,5 | 211,3 |
| D-32 | 16081 | OVERLOAD | 5791 | COMPLETED | 455,9 | 328,4 |
| D-64 | 31937 | OVERLOAD | 10939 | OVERLOAD | 813,0 | 569,2 |
| E-8 | 2652 | COMPLETED | 1919 | COMPLETED | 786,2 | 737,4 |
| E-16 | 5127 | CALLBACK_OVERRUN | 3249 | COMPLETED | 1227,8 | 1141,2 |
| E-32 | 7973 | OVERLOAD | 6684 | COMPLETED | 2106,3 | 1948,0 |
| E-64 | 74730 | OVERLOAD | 11797 | OVERLOAD | 3698,4 | 3408,1 |
| F-8 | 2632 | COMPLETED | 1987 | COMPLETED | 1793,8 | 1756,2 |
| F-16 | 3323 | COMPLETED | 2455 | COMPLETED | 1898,4 | 1849,7 |
| F-32 | 13699 | OVERLOAD | 4227 | COMPLETED | 2340,5 | 2256,0 |
| F-64 | 35959 | OVERLOAD | 7287 | COMPLETED | 3222,2 | 3066,0 |
| F-128 | 44361 | OVERLOAD | 11051 | OVERLOAD | 3230,1 | 3072,1 |
| F-256 | 48282 | OVERLOAD | 15646 | OVERLOAD | 3248,8 | 3084,6 |
| G-8 | 8095 | COMPLETED | 6541 | COMPLETED | 186,4 | 156,1 |
| G-16 | 8031 | COMPLETED | 5822 | COMPLETED | 236,6 | 189,8 |
| G-32 | 11816 | CALLBACK_OVERRUN | 7719 | CALLBACK_OVERRUN | 1416,2 | 1346,5 |
| G-64 | 17767 | OVERLOAD | 12138 | CALLBACK_OVERRUN | 1421,4 | 1350,8 |
| G-128 | 23380 | OVERLOAD | 16121 | OVERLOAD | 1434,1 | 1359,2 |
| G-256 | 31539 | OVERLOAD | 28487 | OVERLOAD | 1449,0 | 1369,1 |
| H-8 | 2289 | COMPLETED | 2044 | COMPLETED | 1230,3 | 1213,2 |
| H-16 | 2748 | COMPLETED | 2271 | COMPLETED | 1257,9 | 1231,3 |
| H-32 | 4088 | COMPLETED | 3857 | COMPLETED | 1313,9 | 1268,9 |
| H-64 | 7648 | OVERLOAD | 6147 | COMPLETED | 1433,5 | 1349,6 |
| H-128 | 11003 | OVERLOAD | 10724 | OVERLOAD | 1444,8 | 1358,2 |
| H-256 | 20438 | OVERLOAD | 16297 | OVERLOAD | 1463,0 | 1370,8 |
<!-- phase-h-results-end -->
