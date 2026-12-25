"""Globals that lie inside another object's record, and places past a variable's end."""

import collections
import os
import re
import shutil
import struct

import inside

from .case import ROOT, failed, fresh, options_with, passed, rel, source


# Names inside another object (port/link/inside.py): a file that defines and writes records, a file that defines names at
# addresses inside them, and one that reads both. The addresses are no game object's.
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
s_outer g_600b00;                                       // used to its table's first place only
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
void *port_test_inside_table() { return &g_600b00; }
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
    """The places past a variable's end (port/link/past.py): the made-up files' four are listed, each with its distance and
    its file; the same files with every place in its variable give none; a place in a variable no object defines is not
    judged, nor what the code of one of the port's C files names (they are optimised); an object that cannot be read is said."""
    pdir, bad = out / "past", []
    shutil.rmtree(pdir, ignore_errors=True)
    pdir.mkdir(parents=True)

    def lines(suffix, defines, more=(), ending=".cpp"):
        built = list(more)
        for name, text in (("home", PAST_HOME), ("names", PAST_NAMES)):
            src, obj = pdir / (name + ".cpp"), pdir / (name + suffix)
            src.write_text(text)
            q = link.run(list(compile_cmd) + defines + ["-c", "-o", os.path.relpath(obj, ROOT),
                                                       os.path.relpath(src, ROOT)])
            if q.returncode != 0:
                raise RuntimeError("%s does not compile: %s" % (name, q.stderr[-500:]))
            built.append({"object": os.path.relpath(obj, ROOT), "file": name + ending})
        table = pdir / "past.tsv"
        said, places = link.past_places(built, table, 1)
        rows = [r.split("\t") for r in table.read_text().splitlines()[1:]] if table.exists() else []
        if len(rows) != len(places) or len(said) != 1 + len(rows):
            bad.append("the list has %d rows, the lines %d, the places %d" % (len(rows), len(said) - 1, len(places)))
        return said[0], sorted((re.search(r"port_test_past_\w+?(?=@|$|\b)", r[0]).group(0)[15:], r[2], r[3], r[4])
                               for r in rows)
    try:
        said, rows = lines("-past.o", ["-DPORT_TEST_PAST"])
        if rows != [("array", "16", "16", "home.cpp"), ("array", "16", "20", "names.cpp"),
                    ("flag", "1", "4", "home.cpp"), ("record", "16", "-4", "names.cpp")] or "4 (past.tsv)" not in said:
            bad.append("the four places: %s %s" % (said, rows))
        # the same objects as those of the port's C files, which are optimised: the start values' two alone
        said, rows = lines("-past.o", ["-DPORT_TEST_PAST"], ending=".c")
        if rows != [("array", "16", "20", "names.c"), ("record", "16", "-4", "names.c")]:
            bad.append("the two places of optimised files: %s %s" % (said, rows))
        broken = pdir / "broken.o"
        broken.write_bytes(b"\x7fELF")
        said, rows = lines("-in.o", [], [{"object": os.path.relpath(broken, ROOT), "file": "broken.cpp"}])
        if rows or ": none of the " not in said or "1 objects not read" not in said:
            bad.append("no place outside: %s %s" % (said, rows))
    except (RuntimeError, AttributeError) as e:
        bad.append(str(e))
    if bad:
        return failed("past: %s" % "; ".join(bad)[:1500])
    return passed("past: a place past a variable's end or before its start is listed with its file, in code and in a start "
                  "value; places in their variables, in one no object defines and in an optimised file's code are not")


def check_inside(link, probe, compile_cmd, out, drv, ms_names):
    """The names inside another object (port/link/inside.py): the made-up program linked with the names apart reads zeros
    through them (the fault), and with the names joined what the records' file wrote; each name's verdict; what cannot be
    joined, in words; the known list's part; and with the port's compiler the same in a Windows image, by its map and its
    bytes; both once more with a file that gives one of the names a weak definition of its own."""
    idir = fresh(out / "inside")
    bad = []

    texts = {"records": INSIDE_RECORDS, "names": INSIDE_NAMES, "main": INSIDE_MAIN}
    for name, text in texts.items():
        (idir / (name + ".cpp")).write_text(text)
    (idir / "weak.cpp").write_text(INSIDE_WEAK)
    (idir / "port_test_fields.h").write_text(INSIDE_FIELDS)
    index = link.SourceIndex()
    for name, text in texts.items():
        index.scan_file(rel(idir / (name + ".cpp")), text)

    def build(cmd, suffix, defines=(), more=()):
        """{the object's name in the lists: its path}, in the link's order"""
        made = collections.OrderedDict()
        for name in ("records", "names", "main") + tuple(more):
            o = idir / (name + suffix)
            q = link.run(list(cmd) + list(defines) + ["-c", "-o", rel(o), rel(idir / (name + ".cpp"))])
            if q.returncode != 0:
                raise RuntimeError("%s does not compile: %s" % (name, q.stderr[-500:]))
            made[rel(o)] = o
        return made

    def planned(objects, known=False):
        tables = dict((k, link.read_symbols(p)) for k, p in objects.items())
        return tables, link.inside_plan(tables, index, False, known, fields()[0])[0]

    def fields(defines=(), reuse=False):
        """The made-up header's record, by its fields' names."""
        return link.inside_fields([rel(idir / "port_test_fields.h")] + [rel(idir / (n + ".cpp")) for n in texts],
                                  list(compile_cmd) + list(defines), idir / "fields", 1, reuse)

    def answer(objects, tables, rows, name):
        """What the program says, linked with the rows joined (None: apart)."""
        names, unlink = link.link_name_map(tables) if ms_names else ({}, {})
        keys = list(objects)
        copies = link.rename_objects(list(objects.values()), keys, tables, names, idir / "link-objects", 1)[0] \
            if names else list(objects.values())
        if rows is not None:
            copies = link.inside_join(rows, keys, copies, idir / "joined", lambda n: names.get(n, n))
        image = idir / name
        q = link.run(drv + ["-no-pie", "-o", rel(image)] + [rel(c) for c in copies] + [
            "-Wl,--unresolved-symbols=ignore-all"])
        if q.returncode != 0 or not image.exists():
            return "the link failed: " + q.stderr[-400:], []
        at = dict((unlink.get(n, n), a) for a, _, n in link.data_symbols(image))
        return link.run([str(image)]).stdout.strip(), inside.misplaced(rows or [], at)
    try:
        objects = build(compile_cmd, ".o")
        tables, rows = planned(objects)
        got = dict((r.ident, (r.verdict, r.record, r.at)) for r in rows
                   if not (r.verdict == "joined" and r.record_home is None))
        if got != INSIDE_WANTED:
            bad.append("the verdicts: %s" % sorted(set(got.items()) ^ set(INSIDE_WANTED.items())))
        # before: the name no file defines is read at address 0, so it gets a home for this one link
        lack = idir / "lacked.cpp"
        lack.write_text("long g_600018;\n")
        q = link.run(list(compile_cmd) + ["-c", "-o", rel(idir / "lacked.o"), rel(lack)])
        apart = dict(objects)
        apart[rel(idir / "lacked.o")] = idir / "lacked.o"
        before, _ = answer(apart, dict((k, link.read_symbols(p)) for k, p in apart.items()), None, "before.elf")
        after, wrong = answer(objects, tables, rows, "after.elf")
        # (before: only the names' own start values are seen, 2, 11 and 6; the record's sum lacks the two it has not)
        if before != "seen 0d0 start 15 after 15 apart 0" or after != "seen 7ff start 23 after 114 apart 0" or wrong:
            bad.append("the program said %r before and %r after, off their places: %s" % (before, after, wrong))
        # the record with no address: from three of its fields, the header read through the file that includes it (a bit
        # field has no address, and a value made from one counts); a field at another place than its name says is said
        bases, elsewhere, asked, unread = fields()
        if [(inside.plain_of(n), a) for n, a in bases.items()] != [("g_port_test_storage", 0x600c00)] or elsewhere or \
                asked != [rel(idir / "port_test_fields.h")] or unread:
            bad.append("the record with no address: %s" % ((bases, elsewhere, asked, unread),))
        bases, elsewhere, _, _ = fields(["-DPORT_TEST_WRONG_FIELD"])
        if list(bases.values()) != [0x600c00] or len(elsewhere) != 1 or \
                not elsewhere[0].startswith("g_600c14 is defined as g_port_test_storage+0x4 "):
            bad.append("a field elsewhere: %s" % ((bases, elsewhere),))
        # --reuse: the answers are kept while the command and the files are the same (a file laid into the folder stands
        # then: it is not made anew), and asked again when the command is another or the header's text is
        header, made = idir / "port_test_fields.h", idir / "fields" / "answers-kept"
        for what, defines, touched, again in (("the first time", (), False, True), ("again", (), False, False),
                                              ("another command", ["-DPORT_TEST_WRONG_FIELD"], False, True),
                                              ("the first command", (), False, True), ("another header", (), True, True)):
            link.STATES.clear()
            if touched:
                header.write_text(header.read_text() + "/* another text */\n")
            made.parent.mkdir(exist_ok=True)
            made.write_text("")                    # stands while the folder is not made anew
            bases, elsewhere, _, _ = fields(defines, True)
            if made.exists() == again or list(bases.values()) != [0x600c00] or len(elsewhere) != len(defines):
                bad.append("the fields with --reuse, %s: %s, %s" % (what, "kept" if made.exists() else "asked again",
                                                                   (bases, elsewhere)))
        # the lists as the joined copies have them
        inside.joined_tables(rows, tables)
        defined = collections.Counter(inside.ident_of(n) for syms in tables.values() for n, t, s in syms
                                      if t not in link.UNDEF_TYPES and inside.ident_of(n))
        if any(defined[n] != 1 for n, w in INSIDE_WANTED.items() if w[0] == "joined"):
            bad.append("a joined name is not defined once in the lists: %s" % dict(defined))
        # a name gone from the objects: no row and no fault, the rest as before
        gone = planned(build(compile_cmd, "-gone.o", ["-DPORT_TEST_NO_LAST", "-Dg_600308=g_600520[1]"]))[1]
        if set(r.ident for r in gone) != set(INSIDE_WANTED) - {"g_600308"} or link.inside_failing(gone):
            bad.append("with one name gone: %s" % sorted(r.ident for r in gone))
        # what cannot be joined: each said, and failing
        for define, name, words in (("PORT_TEST_WRONG_NUMBER", "g_600a0c", "is not the record's there"),
                                    ("PORT_TEST_WRONG_ADDRESS", "g_600a04", "an address"),
                                    ("PORT_TEST_WRONG_OWN", "g_600a08", "a file's own variable"),
                                    ("PORT_TEST_TABLE", "g_600304", "may count on its alignment")):
            failing = link.inside_failing(planned(build(compile_cmd, "-wrong.o", ["-D" + define]))[1])
            line = " ".join(link.inside_lines(failing, []))
            if [r.ident for r in failing] != [name] or words not in line or "CANNOT BE JOINED" not in line:
                bad.append("%s: %s" % (define, [(r.ident, r.why) for r in failing]))
        # an alignment nothing can need: a table of less than 16 bytes, and one the list has as joined whose file's code
        # has no instruction that needs it; one with such an instruction, by its name or through a register, is refused
        if link.inside_failing(planned(build(compile_cmd, "-wrong.o", ["-DPORT_TEST_WRONG_PLACE"]))[1]):
            bad.append("a table of 12 bytes is refused for its alignment")
        list_ = inside.read_known("verdict\trecord\tbytes\tname\tat\twhy\njoined\tg_600300\t24\t*\t-\twhy\n")
        for more, words in (([], None), (["-DPORT_TEST_TABLE_WHOLE"], "needs its alignment (16: movaps %xmm0,"),
                            (["-DPORT_TEST_TABLE_THROUGH"], "may need its alignment (16: movaps %xmm0,(%eax), through a")):
            got = planned(build(compile_cmd, "-wrong.o", ["-DPORT_TEST_TABLE"] + more), list_)[1]
            why = dict((r.ident, r.why) for r in got)["g_600304"]
            if [r.ident for r in link.inside_failing(got)] != (["g_600304"] if words else []) or \
                    (words or "no instruction that needs its alignment") not in why:
                bad.append("a table's alignment, %s: %s" % (more, why))
        # a constant that says another thing than the object's: not joined, and said
        other = planned(build(compile_cmd, "-wrong.o", ["-DPORT_TEST_WRONG_CONSTANT"]))[1]
        if [r.ident for r in other if "DIFFER" in r.why] != ["g_600604"] or \
                "THAT DIFFER: g_600604 in g_600600" not in link.inside_lines(other, [])[0]:
            bad.append("a constant of another value: %s" % [r.why for r in other if r.ident == "g_600604"])
        # the known list: a listed verdict stands, one of another size does not, and what is gone is said
        known = inside.read_known("verdict\trecord\tbytes\tname\tat\twhy\n"
                                  "apart\tg_600000\t36\tg_600004\t0x4\twhy\njoined\tg_600100\t99\tg_600103\t0x3\twhy\n"
                                  "apart\tg_600400\t64\t*\t-\twhy\napart\tg_600f00\t64\t*\t-\twhy\n")
        tables = dict((k, link.read_symbols(p)) for k, p in objects.items())
        elfs = dict((k, inside.Elf(p.read_bytes())) for k, p in objects.items())
        held = dict((r.ident, r) for r in inside.plan(
            tables, elfs.get, lambda keys, names: link.data_offsets([ROOT / k for k in keys], names),
            lambda n: any("[" in d[2] for d in index.var_decls.get(n, ())), known, fields()[0]))
        if held["g_600004"].verdict != "apart" or not held["g_600004"].state.startswith("listed as apart") or \
                held["g_600103"].state != "new" or held["g_600408"].state or held["g_600008"].state != "new" or \
                inside.gone(held.values(), known) != [("g_600f00", "*")]:
            bad.append("the known list's part: %s, gone %s" % (
                [(n, r.verdict, r.state) for n, r in sorted(held.items())][:4], inside.gone(held.values(), known)))
        listed = inside.read_known((ROOT / inside.KNOWN_FILE).read_text())
        if not listed or not all(v[0] in ("joined", "apart") and v[1] and v[3] for v in listed.values()):
            bad.append("%s: a row without a verdict, a size or a why" % inside.KNOWN_FILE)
        # an alignment asked for: given to the record's section, or refused where the record lies between
        def aligned(kind, rows, made, spell):
            given = set()
            for r in rows:
                obj = kind(made[r.record_home].read_bytes())
                sec, value = obj.place(spell(r.record_name))
                try:
                    copy = link.inside_join([r._replace(align=64)], list(made), list(made.values()),
                                            idir / "aligned", spell, kind)[list(made).index(r.record_home)]
                except ValueError as e:
                    given.add((value % 64 != 0 and "alignment" in str(e), "refused"))
                    continue
                obj = kind(copy.read_bytes())
                given.add(((obj.heads[sec][8] if kind is inside.Elf else 1 << (obj.heads[sec - 1][9] >> 20 & 15) - 1)
                           == 64 and value % 64 == 0, "given"))
            return given
        if aligned(inside.Elf, inside.to_join(rows), objects, str) != {(True, "refused"), (True, "given")}:
            bad.append("an alignment asked for: %s" % aligned(inside.Elf, inside.to_join(rows), objects, str))
        # a name with a weak definition in a file of the port's, and no other: the record's place takes it, for that
        # file's own reads too
        weak = build(compile_cmd, "-weak.o", ["-DPORT_TEST_WEAK"], ("weak",))
        weak_key = rel(idir / "weak-weak.o")
        tables, weak_rows = planned(weak)
        if [(r.verdict, r.homes) for r in weak_rows if r.ident == "g_600018"] != [("joined", (weak_key,))]:
            bad.append("a weak definition's row: %s" % [r for r in weak_rows if r.ident == "g_600018"])
        said, wrong = answer(weak, tables, weak_rows, "weak.elf")
        if said != after + " weak 43 1" or wrong:
            bad.append("with a weak definition the program said %r, off their places: %s" % (said, wrong))
        # the Windows image, from the ELF objects' rows
        tools = probe.windows_tools() if ms_names else None
        if tools:
            wcmd = [c for c in link.game_command(options_with(link, compiler="clang", target="msvc"), probe)[0]
                    if c != "-fsyntax-only"]

            def windows_rows(rows, objects, coff):
                """The rows with the Windows objects in the ELF ones' places."""
                other = dict(zip(objects, coff))
                return [r._replace(homes=tuple(other[k] for k in r.homes), record_home=other[r.record_home])
                        for r in inside.to_join(rows)]

            def windows_image(rows, coff, name):
                """The image linked with the rows joined: (its path, {name: address}, the rows' names off their
                places, the linker's words)."""
                paths = link.inside_join(rows, list(coff), list(coff.values()), idir / "windows",
                                         link.windows_coff_name, inside.Coff)
                image = idir / name
                q = link.run([tools["lld"], "/NOLOGO", "/NODEFAULTLIB", "/SUBSYSTEM:CONSOLE", "/ENTRY:main",
                              "/FORCE:UNRESOLVED", "/SAFESEH:NO", "/OUT:%s" % image,
                              "/MAP:%s" % image.with_suffix(".map")] + [str(p) for p in paths])
                at = dict((link.windows_elf_name(n), a) for a, n in link.windows_map(image.with_suffix(".map"))[0])
                return image, at, q.stderr[-300:]

            def start_words(image, at, name, count):
                """The first numbers of a variable's start value in the image."""
                data = image.read_bytes()
                base = struct.unpack_from("<I", data, struct.unpack_from("<I", data, 0x3c)[0] + 52)[0]
                read = link.pe_reader(image)
                by = dict((inside.ident_of(n) or inside.plain_of(n), a) for n, a in at.items())
                return struct.unpack("<%dI" % count, read(by[name] - base, 4 * count)) if read else None
            coff = build(wcmd, ".obj")
            wrows = windows_rows(rows, objects, coff)
            if aligned(inside.Coff, wrows, coff, link.windows_coff_name) != {(True, "refused"), (True, "given")}:
                bad.append("an alignment asked for in a COFF object: %s" % aligned(
                    inside.Coff, wrows, coff, link.windows_coff_name))
            for joined in (False, True):
                image, at, words = windows_image(wrows if joined else [], coff, "inside.exe")
                off = inside.misplaced(wrows, at)
                if len(off) != (0 if joined else len(wrows)):
                    bad.append("the Windows image, %s: %d of %d names off their places %s %s" % (
                        "joined" if joined else "apart", len(off), len(wrows), off[:4], words))
            starts = [start_words(image, at, n, 3) for n in ("g_600200", "g_600900")]
            if starts != [(1, 2, 3), (0, 6, 0)]:
                bad.append("the Windows image's start values: %s" % starts)
            # the weak definition there, an entry of another kind: it stays in its object and gives way in the link
            coff = build(wcmd, "-weak.obj", ["-DPORT_TEST_WEAK"], ("weak",))
            wrows = windows_rows(weak_rows, weak, coff)
            image, at, words = windows_image(wrows, coff, "weak.exe")
            off = inside.misplaced(wrows, at)
            kept = start_words(image, at, "port_test_inside_weak_at", 1)
            place = [a for n, a in at.items() if inside.ident_of(n) == "g_600000"]
            if off or kept != (place[0] + 0x18,):
                bad.append("a weak definition in a Windows object: off their places %s; its file keeps the address %s, "
                           "the record is at %s %s" % (off[:4], kept, place, words))
    except (RuntimeError, ValueError, KeyError, struct.error) as e:
        bad.append("%s: %s" % (type(e).__name__, e))
    if bad:
        return failed("inside: " + "; ".join(bad)[:1800])
    return passed("inside: %d names at addresses inside another object: linked apart, the program reads %r; with the %d "
          "that lie in a record joined, %r; start values carried; a too long array, an overlapped object and a constant "
          "left apart; four that cannot be joined said; a table's alignment asked for only where its file's code needs it; the known list held to; a record with no address found by three of its "
          "fields' names, one of them elsewhere said, and the answers kept with --reuse until the command or a file "
          "is another; a name the port defines weakly takes the record's place%s" % (
              len(INSIDE_WANTED), before, sum(1 for w in INSIDE_WANTED.values() if w[0] == "joined"), after,
              "; the same places, start values and weak name in a Windows image" if tools else ""))
