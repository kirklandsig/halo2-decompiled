"""Keep American spelling in the port, tools, tests and guides, including parts of names."""

from pathlib import Path

HERE = Path(__file__).resolve()
ROOT = HERE.parents[1]

# Use whole words so that raised, promised, cancellation and the plural analyses pass.
SPELLINGS = set(b"""
    colour colours coloured colouring centre centres centred centring grey greys
    neighbour neighbours neighbouring neighbourhood neighbourhoods behaviour behaviours behavioural
    licence licences analyse analysed analysing analyser analysers favour favours favoured favouring
    honour honours honoured honouring catalogue catalogues metre metres travelled travelling
    labelled labelling unlabelled cancelled cancelling signalled signalling learnt towards
    anticlockwise armour armoured
""".split())
for stem in b"minim maxim optim random initial normal summar raster recogn synthes organ serial penal".split():
    for ending in b"ise ised ises ising iser isers isation isations".split():
        SPELLINGS.add(stem + ending)
        SPELLINGS.add(b"un" + stem + ending)

# Split snake_case names and words next to digits in the same pass as the prose.
LETTERS = bytes(i if 97 <= i <= 122 else 32 for i in range(256))


def words(data):
    return data.lower().translate(LETTERS).split()


def without_exceptions(path, line):
    if path == "docs/PROGRESS.md" and line.startswith(b"- @"):
        return b""  # Attributed change notes.
    if path == "port/runtime/gamepad_windows_test_library.h":
        line = line.replace(b"STATUS_CANCELLED", b"")  # Windows status code.
    if path == "docs/notes/SOURCES.md":
        line = line.replace(b"surface_colour_queries.md", b"")  # Historical title.
    if path == "port/compat/console_results/tree_cells.cpp":
        line = line.replace(b"sphere.centre", b"")  # Game field.
    if path.startswith("port/compat/"):
        for name in (b"is_optimised", b"before_optimiser", b"after_optimiser"):
            line = line.replace(name, b"")  # Called by the ARM compiler tools.
    if path.startswith("port/graphics/"):
        line = line.replace(b"port_vulkan_depth_colour_counts", b"")  # ARM counter test.
    if path.startswith("port/winplay/"):
        line = line.replace(b"no_randomisation", b"")  # Called by port/checks.
        line = line.replace(b"driver_rules.armoured import", b"").replace(b"import armoured as", b"")
    if path == "port/winplay/driver_rules/__init__.py":
        line = line.replace(b'("armoured",', b"")  # The state table names the module that writes each key.
    # Existing module paths and the decoder's distributed license file.
    return line.replace(b"armoured.py", b"").replace(b"film-decoder-licence.txt", b"")


def test_american_spelling():
    problems = []
    for folder in ("port", "tools", "tests", "docs"):
        for file in (ROOT / folder).rglob("*"):
            if not file.is_file() or file.suffix == ".pyc" or file == HERE:
                continue
            path = file.relative_to(ROOT).as_posix()
            # Separate work areas and the historical rename index.
            if path.startswith(("port/macos/", "port/compat/not_x86/", "port/checks/", "port/library/startup",
                                "port/library/disc_image", "docs/RENAMES.tsv")):
                continue
            for part in words(without_exceptions(path, file.name.encode())):
                if part in SPELLINGS:
                    problems.append(f"{path} {part.decode()}")
            data = file.read_bytes()
            if b"\0" in data:
                continue
            if SPELLINGS.isdisjoint(words(data)):
                continue
            for number, line in enumerate(data.splitlines(), 1):
                for word in words(without_exceptions(path, line)):
                    if word in SPELLINGS:
                        problems.append(f"{path}:{number} {word.decode()}")
    assert not problems, "\n" + "\n".join(problems)
