"""Test how the linker handles globals inside records and references outside variables.
Start with check_inside to see when a global shares storage with a field of a record.
Start with check_past to see which out-of-bounds references the linker reports."""

import collections
import re
import struct

import inside
import object_files
import whole

from .case import ROOT, failed, fresh, options_with, passed, rel, source, verdict


# INSIDE_RECORDS writes the records. INSIDE_NAMES reads and writes separate globals whose names give addresses
# inside those records. INSIDE_MAIN checks whether the two see each other's writes. The addresses are invented.
INSIDE_RECORDS = """
struct s_record { long first; long handle; float values[4]; long lacked; char tail[8]; };
s_record g_600000;                                      // used by its fields
bool g_600100[16];                                      // an array used as a record, by its places
struct s_start { long a, b, c; };
s_start g_600200 = { 1, 0, 3 };                         // b's start value is in the other file
struct s_outer { long head; long table[4]; long tail; };
s_outer g_600300 = { 7, { 0, 11, 0, 0 }, 9 };           // a table inside, and a name inside that
char g_600400[64];                                      // a text of 8 bytes declared 64 long
struct s_long { long a[16]; };
s_long g_600500;                                        // the next object begins inside it
extern const long g_600600[4] = { 1, 2, 3, 4 };         // read only
extern "C" { s_start g_600700; }                        // a C name
s_record g_600800;                                      // the name is this file's too
long g_600804;
s_start g_600900;                                       // no start value, a name of its own with one
long g_600a00[4] = { 0, 0, 0, 5 };
s_outer g_600b00;                                       // only table[0] is used directly. The other file checks later elements through a pointer.
struct s_storage { long first, second; long values[2]; long bits : 8; long last; };
#include "port_test_fields.h"
s_storage g_port_test_storage;                          // no address in its name: its fields' names give it
void port_test_inside_write()
{
	g_600000.handle = 41; g_600000.values[2] = 2.5f; g_600000.lacked = 43; g_600000.tail[7] = 1;
	g_600100[3] = true; g_600100[14] = true;
	g_600400[7] = 1; g_600500.a[9] = 1; g_600b00.table[0] = 1;
	g_port_test_storage.values[1] = 47; g_port_test_storage.last = 1;
	g_600700.b = 44; g_600700.c = 45; g_600800.handle = 46; g_600800.tail[0] = 1; g_600900.c = 1;
}
void *port_test_inside_record() { return &g_600b00; }
long port_test_inside_sum() { return g_600200.a + g_600200.b + g_600200.c + g_600300.table[1] + g_600900.b; }
"""

# a header that names fields of a record with no address in its own name; it needs the record's type from the file that
# includes it
INSIDE_FIELDS = """
extern s_storage g_port_test_storage;
#define g_600c04 (g_port_test_storage.second)
#define g_600c08 (g_port_test_storage.values + 0)
#define g_600c10 (g_port_test_storage.bits)
#ifdef PORT_TEST_WRONG_FIELD
#define g_600c14 (g_port_test_storage.second)
#else
#define g_600c14 (g_port_test_storage.last)
#endif
"""

INSIDE_NAMES = source("inside_names_test.cpp")

# a file of the port's that gives a name inside a record a weak definition of its own, so that a program of its tests links
# without the game's file (as port/graphics/graphics_level.c does); it reads the name, and keeps its address
INSIDE_WEAK = """
extern long g_600018;
__attribute__((weak)) long g_600018 = 0;
long *port_test_inside_weak_at = &g_600018;
long port_test_inside_weak() { return g_600018; }
"""

INSIDE_MAIN = """
extern "C" int __cdecl printf(char const *, ...);
void port_test_inside_write();
long port_test_inside_sum();
long port_test_inside_read(long which);
void port_test_inside_set();
extern long g_600804;
extern char g_600400[64];
#ifdef PORT_TEST_WEAK
extern long g_600018;
extern long *port_test_inside_weak_at;
long port_test_inside_weak();
#endif
int __cdecl main()
{
	long seen = 0, start = port_test_inside_sum();
	port_test_inside_write();
	for (long i = 0; i < 11; i++)
		seen |= port_test_inside_read(i) << i;
	seen |= (g_600804 == 46) << 8;
	port_test_inside_set();
	printf("seen %03lx start %ld after %ld apart %d", seen, start, port_test_inside_sum(), g_600400[8]);
#ifdef PORT_TEST_WEAK
	printf(" weak %ld %d", port_test_inside_weak(), port_test_inside_weak_at == &g_600018);
#endif
	printf("\\n");
	return 0;
}
"""

# {a name: (verdict, record, byte offset in the record)}. joined: the name gets the record's storage. apart: each keeps its
# own, as the object is declared too long or is not used as one record. constant: one of the two is read only, and each
# keeps its own.
INSIDE_WANTED = {
    "g_600004": ("joined", "g_600000", 0x4), "g_600008": ("joined", "g_600000", 0x8),
    "g_600018": ("joined", "g_600000", 0x18), "g_600103": ("joined", "g_600100", 0x3),
    "g_600204": ("joined", "g_600200", 0x4), "g_600304": ("joined", "g_600300", 0x4),
    "g_600308": ("joined", "g_600300", 0x8), "g_600408": ("apart", "g_600400", 0x8),
    "g_600520": ("apart", "g_600500", 0x20), "g_600604": ("constant", "g_600600", 0x4),
    "g_600704": ("joined", "g_600700", 0x4), "g_600804": ("joined", "g_600800", 0x4),
    "g_600904": ("joined", "g_600900", 0x4), "g_600b04": ("joined", "g_600b00", 0x4),
    "g_600b0c": ("joined", "g_600b00", 0xc), "g_600c0c": ("joined", "g_port_test_storage", 0xc)}

# two made-up files for port/link/past.py (check_past): places in the variables they name, at their ends, past them and before
# them, in code and in start values
PAST_HOME = """
struct port_past_record { long a, b; char c[8]; };
port_past_record port_test_past_record = {1, 2};
long port_test_past_array[4];
bool port_test_past_flag;
long port_test_past_behind;
#ifdef PORT_TEST_PAST
long port_test_past_code() { return *(long *)((char *)&port_test_past_flag + 4) + port_test_past_array[4]; }
#else
long port_test_past_code() { return port_test_past_behind + port_test_past_array[3] + port_test_past_record.c[7]; }
#endif
"""

PAST_NAMES = """
struct port_past_record { long a, b; char c[8]; };
extern port_past_record port_test_past_record;
extern long port_test_past_array[4];
extern long port_test_past_elsewhere[2];
#ifdef PORT_TEST_PAST
long *port_test_past_start = &port_test_past_array[5];
char *port_test_past_before = (char *)&port_test_past_record - 4;
#else
long *port_test_past_start = &port_test_past_array[1];
char *port_test_past_before = (char *)&port_test_past_record + 15;
#endif
long *port_test_past_nowhere = &port_test_past_elsewhere[9];
"""


def check_past(link, compile_cmd, out):
    """Check which out-of-bounds references port/link/past.py reports.
    The test files contain two in code and three in initializers. Each report gives the file and byte offset.
    Moving the four reported references in bounds clears the report. The fifth names a variable with no definition
    and is skipped.
    For files marked as C, the check skips code but still examines initializers.
    The summary counts unreadable objects."""
    pdir, bad = fresh(out / "past"), []

    def lines(suffix, defines, more=(), ending=".cpp"):
        """Compile both files and return the summary and sorted (variable, size, offset, file) rows from past.tsv."""
        built = list(more)
        for name, text in (("home", PAST_HOME), ("names", PAST_NAMES)):
            src, obj = pdir / (name + ".cpp"), pdir / (name + suffix)
            src.write_text(text)
            q = link.run(list(compile_cmd) + defines + ["-c", "-o", rel(obj), rel(src)])
            if q.returncode != 0:
                raise RuntimeError("%s does not compile: %s" % (name, q.stderr[-500:]))
            built.append({"object": rel(obj), "file": name + ending})
        table = pdir / "past.tsv"
        said, places = link.past_places(built, table, 1)
        rows = [r.split("\t") for r in table.read_text().splitlines()[1:]] if table.exists() else []
        if len(rows) != len(places) or len(said) != 1 + len(rows):
            bad.append("the list has %d rows, the lines %d, the places %d" % (len(rows), len(said) - 1, len(places)))
        return said[0], sorted((re.search(r"port_test_past_(\w+)", r[0]).group(1), r[2], r[3], r[4])
                               for r in rows)
    try:
        said, rows = lines("-past.o", ["-DPORT_TEST_PAST"])
        if rows != [("array", "16", "16", "home.cpp"), ("array", "16", "20", "names.cpp"),
                    ("flag", "1", "4", "home.cpp"), ("record", "16", "-4", "names.cpp")] or "4 (past.tsv)" not in said:
            bad.append("the four places: %s %s" % (said, rows))
        # Label the objects as .c files so past_places skips their code. Only two initializers name defined variables.
        said, rows = lines("-past.o", ["-DPORT_TEST_PAST"], ending=".c")
        if rows != [("array", "16", "20", "names.c"), ("record", "16", "-4", "names.c")]:
            bad.append("the two places of optimized files: %s %s" % (said, rows))
        broken = pdir / "broken.o"
        broken.write_bytes(b"\x7fELF")
        said, rows = lines("-in.o", [], [{"object": rel(broken), "file": "broken.cpp"}])
        if rows or ": none of the " not in said or "1 objects not read" not in said:
            bad.append("no place outside: %s %s" % (said, rows))
    except (RuntimeError, AttributeError) as e:
        bad.append(str(e))
    if bad:
        return failed("past: %s" % "; ".join(bad)[:1500])
    return passed("past: a place past a variable's end or before its start is listed with its file, in code and in a start "
                  "value; places in their variables, in one no object defines and in an optimized file's code are not")


COFF_ALIGN_SHIFT = 20
COFF_ALIGN_MASK = 0xf
PE32_IMAGE_BASE_OFFSET = 52    # relative to the PE signature


def section_alignment(obj, section):
    """Return the byte alignment of an ELF or COFF section. COFF numbers sections from one."""
    if isinstance(obj, object_files.Elf):
        return whole.ElfSection(*obj.heads[section]).alignment
    flags = whole.CoffSection(*obj.heads[section - 1]).flags
    # COFF stores one plus the base-two logarithm of the alignment.
    encoded = (flags >> COFF_ALIGN_SHIFT) & COFF_ALIGN_MASK
    return 1 << (encoded - 1)


class InsideCase:
    """Build and link the test program with globals separate from their records and joined to them.
    before and after hold the two runs' output. faults collects failed checks."""

    def __init__(self, case):
        self.case, self.link, self.folder, self.faults = case, case.link, fresh(case.out / "inside"), []
        self.texts = {"records": INSIDE_RECORDS, "names": INSIDE_NAMES, "main": INSIDE_MAIN}
        for name, text in dict(self.texts, weak=INSIDE_WEAK).items():
            (self.folder / (name + ".cpp")).write_text(text)
        self.header = self.folder / "port_test_fields.h"
        self.header.write_text(INSIDE_FIELDS)
        self.index = self.link.SourceIndex()
        for name, text in self.texts.items():
            self.index.scan_file(rel(self.folder / (name + ".cpp")), text)
        self.objects = self.build()
        self.tables, self.rows = self.planned(self.objects)

    def expect(self, good, words):
        if not good:
            self.faults.append(words)

    # ---- the program's steps

    def build(self, *defines, suffix=".o", more=(), cmd=None):
        """{an object's name in the lists: its path}, in the link's order."""
        made = collections.OrderedDict()
        for name in ("records", "names", "main") + tuple(more):
            obj = self.folder / (name + suffix)
            p = self.link.run((cmd or self.case.compile_cmd) + ["-D" + d for d in defines] + [
                "-c", "-o", rel(obj), rel(self.folder / (name + ".cpp"))])
            if p.returncode:
                raise RuntimeError("%s does not compile: %s" % (name, p.stderr[-500:]))
            made[rel(obj)] = obj
        return made

    def read(self, objects):
        return dict((key, self.link.read_symbols(path)) for key, path in objects.items())

    def fields(self, defines=(), reuse=False):
        """Infer the record's base address from the addresses in its field names.
        Return bases by record symbol, conflicting address reports, files with field names and unread files."""
        return self.link.inside_fields([rel(self.header)] + [rel(self.folder / (n + ".cpp")) for n in self.texts],
                                       self.case.compile_cmd + list(defines), self.folder / "fields", 1, reuse)

    def planned(self, objects, known=False):
        """(the objects' symbols, a row for each pair of a name and an object it lies inside)"""
        tables = self.read(objects)
        return tables, self.link.inside_plan(tables, self.index, False, known, self.fields()[0])[0]

    def rows_with(self, *defines, known=False):
        """The rows of the program built with these macros, which change its names, tables or code."""
        return self.planned(self.build(*defines, suffix="-other.o"), known)[1]

    def answer(self, objects, tables, rows, name):
        """Link and run the program. Return its output and a list of joined names missing or at the wrong address.
        Pass None for rows to keep the globals separate from their records.
        If the link fails, return the error message and an empty list."""
        link, keys, paths = self.link, list(objects), list(objects.values())
        names, unlink = link.link_name_map(tables) if self.case.ms_names else ({}, {})
        if names:
            paths = link.rename_objects(paths, keys, tables, names, self.folder / "link-objects", 1)[0]
        if rows is not None:
            paths = link.inside_join(rows, keys, paths, self.folder / "joined", lambda n: names.get(n, n))
        image = self.folder / name
        p = link.run(self.case.drv + ["-no-pie", "-o", rel(image)] + [rel(path) for path in paths] + [
            "-Wl,--unresolved-symbols=ignore-all"])
        if p.returncode or not image.exists():
            return "the link failed: " + p.stderr[-400:], []
        at = dict((unlink.get(n, n), a) for a, _, n in link.data_symbols(image))
        return link.run([str(image)]).stdout.strip(), inside.misplaced(rows or [], at)

    # ---- what is looked at

    def verdicts(self):
        """Check each name's verdict, record and offset against INSIDE_WANTED.
        Skip a joined row with no record_home. Another row already joins that name."""
        got = dict((r.ident, (r.verdict, r.record, r.at)) for r in self.rows
                   if not (r.verdict == "joined" and r.record_home is None))
        self.expect(got == INSIDE_WANTED, "the verdicts: %s" % sorted(set(got.items()) ^ set(INSIDE_WANTED.items())))

    def apart_and_joined(self):
        """Run the program with separate and joined globals and check which writes each run sees.
        With separate storage, only the initial values tested by bits 4, 6 and 7 match (0d0).
        The record sum stays at 1 + 0 + 3 + 11 + 0 = 15. The separate link defines g_600018 so it is safe to read.
        With shared storage, all 11 bits match (7ff). The globals supply 2 and 6, so the sum starts at 23.
        Writes through the globals change the sum to 1 + 20 + 3 + 30 + 60 = 114."""
        lacked = self.case.compiled(self.folder, "lacked.cpp", "long g_600018;\n")
        apart = dict(self.objects, **{rel(lacked): lacked})
        self.before, _ = self.answer(apart, self.read(apart), None, "before.elf")
        self.after, wrong = self.answer(self.objects, self.tables, self.rows, "after.elf")
        self.expect(self.before == "seen 0d0 start 15 after 15 apart 0" and
                    self.after == "seen 7ff start 23 after 114 apart 0" and not wrong,
                    "the program said %r before and %r after, off their places: %s" % (self.before, self.after, wrong))

    def record_without_address(self):
        """Infer the record's base address from three field macros. The pointer expression counts, the bit field does not.
        Check that a macro naming the wrong field is reported."""
        bases, elsewhere, asked, unread = self.fields()
        self.expect([(inside.plain_of(n), a) for n, a in bases.items()] == [("g_port_test_storage", 0x600c00)] and
                    not elsewhere and asked == [rel(self.header)] and not unread,
                    "the record with no address: %s" % ((bases, elsewhere, asked, unread),))
        bases, elsewhere, _, _ = self.fields(["-DPORT_TEST_WRONG_FIELD"])
        self.expect(list(bases.values()) == [0x600c00] and len(elsewhere) == 1 and
                    elsewhere[0].startswith("g_600c14 is defined as g_port_test_storage+0x4 "),
                    "a field elsewhere: %s" % ((bases, elsewhere),))

    def fields_kept(self):
        """Check that --reuse keeps the field offsets until the command or header changes.
        Recomputing the offsets recreates the folder and removes the marker file."""
        marker = self.folder / "fields" / "answers-kept"
        for what, defines, touched, expect_rebuild in (
                ("the first time", (), False, True), ("again", (), False, False),
                ("another command", ["-DPORT_TEST_WRONG_FIELD"], False, True),
                ("the first command", (), False, True), ("another header", (), True, True)):
            # STATES keeps the digests of the files read so far. Clear it so that a changed header is read again.
            self.link.STATES.clear()
            if touched:
                self.header.write_text(self.header.read_text() + "/* another text */\n")
            marker.parent.mkdir(exist_ok=True)
            marker.write_text("")
            bases, elsewhere, _, _ = self.fields(defines, True)
            rebuilt = not marker.exists()
            self.expect(rebuilt == expect_rebuild and list(bases.values()) == [0x600c00] and len(elsewhere) == len(defines),
                        "the fields with --reuse, %s: %s, %s" % (
                            what, "asked again" if rebuilt else "kept", (bases, elsewhere)))

    def lists_after(self):
        """Update the link's lists in place and check that each joined name is defined once, as in the joined copies."""
        inside.joined_tables(self.rows, self.tables)
        defined = collections.Counter(inside.ident_of(n) for symbols in self.tables.values() for n, kind, _ in symbols
                                      if kind not in self.link.UNDEF_TYPES and inside.ident_of(n))
        self.expect(all(defined[n] == 1 for n, wanted in INSIDE_WANTED.items() if wanted[0] == "joined"),
                    "a joined name is not defined once in the lists: %s" % dict(defined))

    def name_gone(self):
        """A name gone from the objects: no row and no fault, the rest as before.
        The second macro turns the file's remaining use of g_600308 into g_600520[1], so that nothing names it."""
        rows = self.rows_with("PORT_TEST_NO_LAST", "g_600308=g_600520[1]")
        self.expect(set(r.ident for r in rows) == set(INSIDE_WANTED) - {"g_600308"} and not self.link.inside_failing(rows),
                    "with one name gone: %s" % sorted(r.ident for r in rows))

    def cannot_be_joined(self):
        for define, name, words in (("PORT_TEST_WRONG_NUMBER", "g_600a0c", "is not the record's there"),
                                    ("PORT_TEST_WRONG_ADDRESS", "g_600a04", "an address"),
                                    ("PORT_TEST_WRONG_OWN", "g_600a08", "a file's own variable"),
                                    ("PORT_TEST_TABLE", "g_600304", "may count on its alignment")):
            failing = self.link.inside_failing(self.rows_with(define))
            line = " ".join(self.link.inside_lines(failing, []))
            self.expect([r.ident for r in failing] == [name] and words in line and "CANNOT BE JOINED" in line,
                        "%s: %s" % (define, [(r.ident, r.why) for r in failing]))

    def needed_alignment(self):
        """Checks when a table's alignment prevents it from being joined to a record.
        The smaller table can be joined. The larger one is refused even when listed for joining if an aligned move
        accesses it directly or may access it through a register."""
        failing = self.link.inside_failing
        self.expect(not failing(self.rows_with("PORT_TEST_SMALL_TABLE")), "a table of 12 bytes is refused for its alignment")
        known = inside.read_known("verdict\trecord\tbytes\tname\tat\twhy\njoined\tg_600300\t24\t*\t-\twhy\n")
        for more, words in (([], None), (["PORT_TEST_TABLE_WHOLE"], "needs its alignment (16: movaps %xmm0,"),
                            (["PORT_TEST_TABLE_THROUGH"], "may need its alignment (16: movaps %xmm0,(%eax), through a")):
            rows = self.rows_with("PORT_TEST_TABLE", *more, known=known)
            why = dict((r.ident, r.why) for r in rows)["g_600304"]
            self.expect([r.ident for r in failing(rows)] == (["g_600304"] if words else []) and
                        (words or "no instruction that needs its alignment") in why,
                        "a table's alignment, %s: %s" % (more, why))

    def other_constant(self):
        """Check that the linker reports a constant whose value differs from the value in the record.
        The constant stays separate from the record."""
        rows = self.rows_with("PORT_TEST_WRONG_CONSTANT")
        self.expect([r.ident for r in rows if "DIFFER" in r.why] == ["g_600604"] and
                    "THAT DIFFER: g_600604 in g_600600" in self.link.inside_lines(rows, [])[0],
                    "a constant of another value: %s" % [r.why for r in rows if r.ident == "g_600604"])

    def known_list(self):
        """Check how the linker applies the list of known verdicts and reports missing entries.
        A verdict applies only when the record size matches. A different size makes the pair new.
        Each entry in the repository's list must give a verdict of joined or apart, a size and a reason."""
        known = inside.read_known("verdict\trecord\tbytes\tname\tat\twhy\n"
                                  "apart\tg_600000\t36\tg_600004\t0x4\twhy\njoined\tg_600100\t99\tg_600103\t0x3\twhy\n"
                                  "apart\tg_600400\t64\t*\t-\twhy\napart\tg_600f00\t64\t*\t-\twhy\n")
        elfs = dict((key, object_files.Elf(path.read_bytes())) for key, path in self.objects.items())
        rows = dict((r.ident, r) for r in inside.plan(
            self.read(self.objects), elfs.get, lambda keys, names: self.link.data_offsets([ROOT / k for k in keys], names),
            lambda n: any("[" in d[2] for d in self.index.var_decls.get(n, ())), known, self.fields()[0]))
        gone = inside.gone(rows.values(), known)
        self.expect(rows["g_600004"].verdict == "apart" and rows["g_600004"].state.startswith("listed as apart") and
                    rows["g_600103"].state == "new" and not rows["g_600408"].state and rows["g_600008"].state == "new" and
                    gone == [("g_600f00", "*")],
                    "the known list's part: %s, gone %s" % ([(n, r.verdict, r.state) for n, r in sorted(rows.items())][:4], gone))
        listed = inside.read_known((ROOT / inside.KNOWN_FILE).read_text())
        self.expect(listed and all(v[0] in ("joined", "apart") and v[1] and v[3] for v in listed.values()),
                    "%s: a row without a verdict, a size or a why" % inside.KNOWN_FILE)

    def asked_alignment(self, kind, rows, objects, spell):
        """Check that the section gets 64-byte alignment only if the record's offset is a multiple of 64.
        kind reads ELF or COFF objects. spell converts a symbol name to the object's spelling."""
        seen = set()
        for r in rows:
            section, value = kind(objects[r.record_home].read_bytes()).place(spell(r.record_name))
            try:
                paths = self.link.inside_join([r._replace(align=64)], list(objects), list(objects.values()),
                                              self.folder / "aligned", spell, kind)
            except ValueError as e:
                seen.add((value % 64 != 0 and "alignment" in str(e), "refused"))
                continue
            obj = kind(paths[list(objects).index(r.record_home)].read_bytes())
            given = section_alignment(obj, section)
            seen.add((given == 64 and value % 64 == 0, "given"))
        self.expect(seen == {(True, "refused"), (True, "given")}, "an alignment asked for in %s objects: "
                                                                  "%s" % (kind.__name__, seen))

    def asked_alignment_here(self):
        self.asked_alignment(object_files.Elf, inside.to_join(self.rows), self.objects, str)

    def weak_definition(self):
        """A name with a weak definition in a file of the port's, and no other: the record's place takes it, for that file's own
        reads too."""
        self.weak = self.build("PORT_TEST_WEAK", suffix="-weak.o", more=("weak",))
        tables, self.weak_rows = self.planned(self.weak)
        rows = [r for r in self.weak_rows if r.ident == "g_600018"]
        self.expect([(r.verdict, r.homes) for r in rows] == [("joined", (rel(self.folder / "weak-weak.o"),))],
                    "a weak definition's row: %s" % rows)
        said, wrong = self.answer(self.weak, tables, self.weak_rows, "weak.elf")
        self.expect(said == self.after + " weak 43 1" and not wrong,
                    "with a weak definition the program said %r, off their places: %s" % (said, wrong))

    # ---- the same in a Windows program

    def windows_build(self, rows, objects, *defines, **how):
        """Build the Windows objects and return them with the rows to join.
        Replace the ELF object names in each row with the corresponding COFF object names.
        Both builds must produce the objects in the same order."""
        cmd = [c for c in self.link.game_command(options_with(self.link, compiler="clang", target="msvc"), self.case.probe)[0]
               if c != "-fsyntax-only"]
        coff = self.build(*defines, cmd=cmd, **how)
        other = dict(zip(objects, coff))
        return coff, [r._replace(homes=tuple(other[k] for k in r.homes), record_home=other[r.record_home])
                      for r in inside.to_join(rows)]

    def windows_image(self, rows, coff, name):
        """Windows link with the rows joined (program file, {name: address}, last 300 characters of stderr)."""
        link, image = self.link, self.folder / name
        paths = link.inside_join(rows, list(coff), list(coff.values()), self.folder / "windows", link.windows_coff_name, object_files.Coff)
        p = link.run([self.case.probe.windows_tools()["lld"], "/NOLOGO", "/NODEFAULTLIB", "/SUBSYSTEM:CONSOLE", "/ENTRY:main",
                      "/FORCE:UNRESOLVED", "/SAFESEH:NO", "/OUT:%s" % image, "/MAP:%s" % image.with_suffix(".map")] +
                     [str(path) for path in paths])
        places = link.windows_map(image.with_suffix(".map"))[0]
        return image, dict((link.windows_elf_name(n), a) for a, n in places), p.stderr[-300:]

    def start_words(self, image, at, name, count):
        """The first numbers of a variable's start value in a Windows program."""
        data = image.read_bytes()
        pe, = struct.unpack_from("<I", data, self.link.PE_HEADER_OFFSET)
        base, = struct.unpack_from("<I", data, pe + PE32_IMAGE_BASE_OFFSET)
        where = dict((inside.ident_of(n) or inside.plain_of(n), a) for n, a in at.items())[name]
        return struct.unpack("<%dI" % count, self.link.pe_reader(image)(where - base, 4 * count))

    def windows_places(self):
        """The names are off their places in the program linked apart, and at them, with their start values, in the joined one."""
        coff, rows = self.windows_build(self.rows, self.objects, suffix=".obj")
        self.asked_alignment(object_files.Coff, rows, coff, self.link.windows_coff_name)
        for what, joined, off_place in (("apart", [], len(rows)), ("joined", rows, 0)):
            image, at, words = self.windows_image(joined, coff, "inside.exe")
            off = inside.misplaced(rows, at)
            self.expect(len(off) == off_place, "the Windows program, %s: %d of %d names off their places %s %s" % (
                what, len(off), len(rows), off[:4], words))
        starts = [self.start_words(image, at, name, 3) for name in ("g_600200", "g_600900")]
        self.expect(starts == [(1, 2, 3), (0, 6, 0)], "the Windows program's start values: %s" % starts)

    def windows_weak_definition(self):
        """Check that the saved pointer in the Windows program points to the field in the record.
        COFF represents the weak definition differently from ELF. It stays in its object but gives way
        to the joined definition when the linker builds the program."""
        coff, rows = self.windows_build(self.weak_rows, self.weak, "PORT_TEST_WEAK", suffix="-weak.obj", more=("weak",))
        image, at, words = self.windows_image(rows, coff, "weak.exe")
        off, kept = inside.misplaced(rows, at), self.start_words(image, at, "port_test_inside_weak_at", 1)
        record = [a for n, a in at.items() if inside.ident_of(n) == "g_600000"]
        self.expect(not off and kept == (record[0] + 0x18,), "a weak definition in a Windows object: off their places %s; its "
                    "file keeps the address %s, the record is at %s %s" % (off[:4], kept, record, words))


def check_inside(case):
    """The names inside another object (port/link/inside.py), by a made-up program: linked with the names apart it reads zeros
    for fields written only through the records, but still sees the globals' own initial values.
    Joined names see the records' writes. With Microsoft names and Windows tools, check the map and executable bytes.
    Keep the order of the parts. weak_definition needs the output that apart_and_joined keeps in after, and
    windows_weak_definition needs the objects and rows of weak_definition."""
    test = InsideCase(case)
    parts = [test.verdicts, test.apart_and_joined, test.record_without_address, test.fields_kept, test.lists_after, test.name_gone,
             test.cannot_be_joined, test.needed_alignment, test.other_constant, test.known_list, test.asked_alignment_here,
             test.weak_definition]
    windows = case.ms_names and case.probe.windows_tools()
    for part in parts + ([test.windows_places, test.windows_weak_definition] if windows else []):
        part()
    return verdict("inside", test.faults, "%d names at addresses inside another object: linked apart, the program reads %r; with "
                   "the %d that lie in a record joined, %r%s" % (
                       len(INSIDE_WANTED), test.before, sum(1 for w in INSIDE_WANTED.values() if w[0] == "joined"), test.after,
                       "; the same places and start values in a Windows program" if windows else ""))
