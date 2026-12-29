"""The tests that run the original's code beside ours look functions up by name in the finished program.

They need the emulator, the executable and a whole build, so most runs skip them, and a name that was changed in the
source goes unnoticed there. This test needs none of that: it takes the names out of those tests' text and asks whether
the source still has them.
"""
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
# What marks a test that looks names up in the finished program: the fixture with both programs, or the list of symbols.
LOOKS_NAMES_UP = re.compile(r"\bsolver_images\b|\bsymbols\.find\b")
NAME = r"[A-Za-z_]\w*"
PATTERNS = [
    re.compile(rf"\?\?(?:0|1|_7|_G|_E)({NAME})@@"),             # a constructor, a destructor or a class's table
    re.compile(rf"\?({NAME})@({NAME})@@"),                      # a method with its class
    re.compile(rf"['\"]({NAME})::~?({NAME})['\"]"),             # the same, written as in the source
    re.compile(rf"['\"]((?:c|s|g)_physlib_\w+|physlib_\w+)['\"]"),  # a class, a global or a function by itself
]


def names_looked_up(text):
    """Returns the source names that the patterns recognize in a test's text."""
    return {name for pattern in PATTERNS for found in pattern.findall(text)
            for name in (found if isinstance(found, tuple) else (found,))}


def names_in_the_source():
    """Returns identifier-like words from .cpp and .h files in src/ and include/."""
    files = [path for folder in ("src", "include") for path in (ROOT / folder).rglob("*") if path.suffix in (".cpp", ".h")]
    return {word for path in files for word in re.findall(r"[A-Za-z_]\w*", path.read_text(errors="replace"))}


def test_the_comparison_tests_use_names_that_the_source_has():
    tests = {path.name: path.read_text(errors="replace") for path in sorted((ROOT / "tests").glob("test_*.py"))
             if path.name != Path(__file__).name}
    looked_up = {name: names_looked_up(text) for name, text in tests.items() if LOOKS_NAMES_UP.search(text)}
    assert sum(map(len, looked_up.values())) > 100, "the patterns no longer find the names"
    source = names_in_the_source()
    gone = {test: sorted(names - source) for test, names in looked_up.items() if names - source}
    assert not gone, "names that src/ and include/ no longer have"


def test_a_name_is_found_in_each_form():
    text = "'??_7c_one@@6B@' '??0c_two@@QAE@XZ' '?three@c_four@@QAEXXZ' 'c_five::~c_five' 'c_six::seven' 'physlib_eight'"
    assert names_looked_up(text) == {"c_one", "c_two", "three", "c_four", "c_five", "c_six", "seven", "physlib_eight"}
