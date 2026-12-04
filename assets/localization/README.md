# OpenDAW translation catalogs

The 40 root-level locale JSON files are the editable source. `en-US.json` defines
the complete technical key set. Keep user names, paths, protocol identifiers,
shortcuts and named `{placeholders}` unchanged. No runtime translation service is
used. The application falls back to the bundled English reference when a message
or external catalog is unavailable.

`translations.tsv` preserves the original 1,051 translations for each of the
eight original locales. `scripts/localization-catalogs.py --check` preserves every
original non-English translation. Inherited English fallbacks have explicit,
reviewed replacements in `authoring/legacy-review.tsv`; two duplicate entries
reuse existing translations through `authoring/duplicate-aliases.tsv`. The check
requires these exact replacements, all 40 locale IDs, exact key coverage and
placeholder agreement. Additional messages are edited in JSON; the script no
longer overwrites catalogs with TSV-generated files. The English/German addition
source is recorded in `scripts/localization-additions.tsv`.

Structural coverage is not a certificate of linguistic quality. Candidate
translations underwent automated checks and selected terminology review; full
native-speaker review remains open. The delivery report records that distinction
and any remaining suspect terms. English dialect catalogs may legitimately share
most strings; technical names are not English placeholders.

Arabic and Hebrew text use JUCE's bidirectional shaping. Musical timeline and
piano-key directions remain unchanged. Package-owned Noto fonts support Arabic,
Hebrew, Devanagari, Thai and Korean; their sources and OFL licences are in `assets/fonts`.
Other scripts use JUCE's system font fallback and are checked on each QA host.
The five bundled fonts are static regular instances (weight 400, width 100 where
available), generated with fonttools 4.55.8. `assets/fonts/SOURCES.json` records
upstream and derived hashes and the exact axes. No fonts are installed into the OS.
About text uses JUCE's shaped GlyphArrangement stream: the pinned TextLayout
attributed-colour path can omit complex-script tails when glyph and character
counts differ. Tests compare every rendered About row with the complete shaped
glyph stream and cover mixed RTL/Latin input ranges as well as visible bounds.
