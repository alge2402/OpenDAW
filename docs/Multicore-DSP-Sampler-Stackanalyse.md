# Sampler-Stackanalyse für OpenDAW 1.0.1

Der alte reguläre Windows-x64-Debug-Testbuild reproduziert den Absturz von `sampler_c.device` mit Windows-Exitcode `0xC00000FD`. MSVC reserviert in `streamingqa::run` vor dem ersten Fall 732.264 Bytes. Das gemeinsame Stackframe enthält auch die beiden lokalen `SamplerSynth`-Instanzen des RAM-/Streaming-Vergleichs. Die Round-Robin-Tabelle einer Instanz umfasst allein 262.144 Bytes für 16 Kanäle, 128 Noten und 32 Gruppen. Hinzu kommen unter anderem bis zu 64 Stimmen mit Streaming-Cursorn. Dadurch belegen auch Fälle ohne diese Vergleichssynthesizer ihren Platz im Debug-Stackframe.

| Messung | Alter regulärer Build | Korrigierter regulärer Build |
| --- | ---: | ---: |
| `streamingqa::run`, MSVC-Prolog vor `__chkstk` | `0xB2C68` / 732.264 Bytes | `0x2C5D8` / 181.720 Bytes |
| PE-Stackreserve | 1.048.576 Bytes | 1.048.576 Bytes |
| PE-Stackcommit | 4.096 Bytes | 4.096 Bytes |

Der Test reserviert die beiden Synthesizer vor dem Rendern dynamisch. Der reguläre Rendergraph besitzt seine Synthesizer ebenfalls außerhalb des Stacks. Die Änderung reduziert den gemessenen Frame um 550.544 Bytes. Die vier betroffenen Fälle sowie `pitch`, `loops` und `sustain` bestehen mit dem regulären Testprogramm. [Korrektur](../tests/StreamingCases.h) · [CTest-Einzelbelege](../out/qa/dsp-g1/sampler-final.xml)

Die reproduzierte Ausnahme tritt auf dem Testaufrufpfad auf. Die Untersuchungen ergaben keinen Bedarf für zusätzliche temporäre DSP-Puffer oder eine größere Stackreserve. Einen separaten Stack-Hochwasserwert für jeden DSP-Worker hat dieser Testlauf nicht erfasst.
