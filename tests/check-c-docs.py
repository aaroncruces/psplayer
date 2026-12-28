"""Check the teaching notes and C walkthroughs from the project root.

This checks the project's C formatting conventions. It cannot tell whether
a comment really explains a decision. Read each changed block as well.
"""

from hashlib import sha256
from pathlib import Path
import re


# The index links a walkthrough to the first source line of each definition.
# Resolve the links from the Markdown file's directory, just as an editor does.
index = Path("specs/functions/README.md")
reviews = {}
for row in index.read_text().splitlines():
    # A static inline helper can live entirely in its shared header.
    if not row.startswith("| [") or not re.search(r"\.[ch]#L", row):
        continue
    links = re.findall(r"\[([^]]+)\]\(([^)#]+)#([^)]+)\)", row)
    name, review, anchor = links[0]
    for label, relative, line in links[1:]:
        path = (index.parent / relative).resolve().relative_to(Path.cwd())
        if label != line:
            raise SystemExit(f"{path} has mismatched line labels for {name}")
        reviews[path, name.strip("`")] = (line, index.parent / review, anchor)

# Definitions and declarations begin in column one. The return type may
# include a pointer. Allow arguments to continue across several lines.
signature = re.compile(r"^[A-Za-z_][\w *]*?\b(\w+)\s*\([^;{}()]*\)\s*([;{])", re.M)
# These original PSP Music Center files are reading examples. Check the
# archive bytes in place of adding YAPMP comments to someone else's source.
pmc = Path("src/third_party/psp-music-center")
originals = set()
for record in (pmc / "SHA256SUMS").read_text().splitlines():
    checksum, name = record.split("  ", 1)
    original = pmc / name
    if sha256(original.read_bytes()).hexdigest() != checksum:
        raise SystemExit(f"Original PSP Music Center file changed: {original}")
    originals.add(original)

files = functions = declarations = decisions = 0
for tree in (Path("src"), Path("tests")):
    for path in sorted(tree.rglob("*")):
        # Preserve upstream source comments and license blocks as published.
        # The YAPMP adapter and all project headers still get the full check.
        if path in originals or path.is_relative_to("src/third_party/ffmpeg-0.8.2"):
            continue
        if path.suffix not in (".c", ".h"):
            continue
        files += 1
        source = path.read_text()
        intro = source.partition("*/")[0]
        if f"@file {path.name}" not in intro or " *\n * " not in intro:
            raise SystemExit(f"{path} needs a named @file and a paragraph on how it works")

        # Ignore comment text during the search but preserve offsets into
        # the real file. This keeps line numbers correct for multiline docs.
        code = list(source)
        for comment in re.finditer(r"/\*.*?\*/|//[^\n]*", source, re.S):
            for offset in range(comment.start(), comment.end()):
                if code[offset] != "\n":
                    code[offset] = " "
        # Require a nearby explanation for each decision or loop. It may
        # introduce the condition or be the first comment inside its block.
        clean = "".join(code)
        lines = source.splitlines()
        for i, line in enumerate(clean.splitlines()):
            if not re.match(r"^\s*(?:}\s*)?(?:if|else|switch|for|while|do)\b", line):
                continue
            decisions += 1
            above = i > 0 and lines[i - 1].rstrip().endswith("*/")
            inside = line.rstrip().endswith("{") and lines[i + 1].lstrip().startswith("/*")
            if not (above or inside):
                raise SystemExit(f"{path}:{i + 1} needs the reason for this branch or loop")

        for match in signature.finditer(clean):
            name, ending = match.groups()
            if path.suffix == ".c" and ending == ";":
                # External PSP driver imports have no project definition.
                continue
            line = source.count("\n", 0, match.start()) + 1
            where = f"{path}:{line} {name}"
            doc = source[:match.start()].rstrip().rpartition("/**")[2]
            if doc.count("*/") != 1 or not doc.endswith("*/") or "@brief" not in doc or " *\n * " not in doc:
                raise SystemExit(f"{where} needs a Doxygen contract and teaching paragraph")
            entry = reviews.pop((path, name), None)
            if not entry or entry[0] != f"L{line}":
                raise SystemExit(f"{where} needs a current link in {index}")
            if ending == ";":
                declarations += 1
                continue

            # In our C style only the closing brace of the whole function
            # starts in column one. Compare that entire span with the review.
            functions += 1
            end = source.index("\n}", match.end()) + 2
            body = source[match.start():end]
            text = entry[1].read_text()
            heading = f"[`{name}`]("
            section = text.partition(heading + "../")[2].split("\n##", 1)[0]
            if f"{path}#L{line})" not in section or f"```c\n{body}\n```" not in section:
                raise SystemExit(f"{where} needs a refreshed walkthrough in {entry[1]}")

if reviews:
    raise SystemExit(f"Remove obsolete C links from {index}: {list(reviews)}")
print(f"PASS {files} C files and headers, {functions} full functions, {declarations} declarations, {decisions} decisions and loops")
