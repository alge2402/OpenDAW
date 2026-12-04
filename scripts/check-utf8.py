"""Validate source encoding and explicit Unicode literals at the JUCE boundary."""
from pathlib import Path
import re
import sys

root = Path(__file__).resolve().parents[1]
errors = []
# Recognize comments too, so quoted examples in comments are not string literals.
tokens = re.compile(r'//[^\n]*|/\*.*?\*/|(?:u8|u|U|L)?"(?:[^"\\]|\\.)*"', re.S)
count = 0
for directory in ("src", "tests", "cmake"):
    for path in sorted((root / directory).rglob("*")):
        if not path.is_file() or path.suffix not in (".cpp", ".h", ".cmake", ".txt"):
            continue
        count += 1
        relative = path.relative_to(root).as_posix()
        try:
            source = path.read_bytes().decode("utf-8-sig", errors="strict")
        except UnicodeError as exc:
            errors.append(f"{relative}: invalid UTF-8: {exc}")
            continue
        for match in tokens.finditer(source):
            token = match.group()
            if token.startswith(("//", "/*")):
                continue
            # Common signatures of UTF-8 bytes decoded a second time as CP1252.
            if re.search(r"[\u00c3\u00c2][\u0080-\u00bf]|\u00e2\u20ac|\ufffd", token):
                line = source.count("\n", 0, match.start()) + 1
                errors.append(f"{relative}:{line}: damaged literal {ascii(token)}")
            if not (relative.startswith(("src/ui/", "src/app/")) and token.startswith('"') and any(ord(c) > 127 for c in token)):
                continue
            # Explicit fromUTF8 is the other supported JUCE boundary. Check the
            # call immediately before this literal, without exempting a line's
            # unrelated implicit string conversions.
            prefix = source[max(0,match.start()-4096):match.start()]
            explicit_utf8 = re.search(r'\b(?:juce::)?String::fromUTF8\s*\((?:\s*"(?:[^"\\]|\\.)*")*\s*$', prefix)
            # These constructors consume UTF-8 bytes rather than invoking the
            # JUCE ASCII constructor (l10n::Text calls fromUTF8 internally).
            utf8_bytes = re.search(r'\b(?:std::string|l10n::Text)\s*\(\s*$', prefix)
            if not (explicit_utf8 or utf8_bytes):
                line = source.count("\n", 0, match.start()) + 1
                errors.append(f"{relative}:{line}: non-ASCII JUCE literal needs u8 prefix or String::fromUTF8")
if errors:
    print("\n".join(errors))
    sys.exit(1)
print(f"UTF-8 source and JUCE literal audit passed ({count} files)")
