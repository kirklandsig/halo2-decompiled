"""port/winplay/tests/test_memory.py: the running program's memory: watched places, and the room left below 4 GB."""

import math
import os
import struct

from winplay import image, memory, pad_scripts, room, watched
from winplay.tests.support import capture, check, scratch_folder
from winplay.tests.stage import Stage
from winplay.tests.worlds import ScriptMemory


def watcher_of(mem, **addresses):
    """A memory.Watcher that reads MEM, with the image at 0x10000000: it, and how far the image lies from its own base."""
    w = memory.Watcher.__new__(memory.Watcher)
    w.mem, w.base, w.addresses = mem, 0x10000000, addresses
    return w, w.base - image.IMAGE_BASE


@check
def watch_spec_forms():
    """--watch's specs: the camera's name stands for two, the sound work count's and the first player's unit's for one, and a
    bad kind or form is refused; a global's address is found in the map by its C++ or C name, never by a longer name's."""
    got, bad = memory.watch_specs(["camera", "g_x->0x44+8:u16", "g_x:f64", "g x"])
    assert [g[0] for g in got] == ["g_render_view_storage:f32x3", "g_render_view_storage+0xc:f32x3",
                                   "g_x->0x44+8:u16"] and bad == ["g_x:f64", "g x"], (got, bad)
    assert got[2][2] == [("->", 0x44), ("+", 8)] and got[2][3] == "u16", got[2]
    for name, spec in (("player", "g_player_records->0x44->0x2c:unit"), ("sound-work", "port_link_work_calls:u32")):
        got, bad = memory.watch_specs([name])
        assert [g[0] for g in got] == [spec] and not bad, got
    rows = [(0x401000, "?g_xy@@3HA"), (0x402000, "?g_x@@3Us_x@@A"), (0x403000, "_g_c"), (0x404000, "?g_x2@@3HA"),
            (0x405000, "_port_link_work_calls")]
    found = [image.symbol_address(rows, name) for name in ("g_x", "g_c", "port_link_work_calls", "g_y")]
    assert found == [0x402000, 0x403000, 0x405000, None], found
    return "4 specs, 3 addresses"


@check
def watch_unit_centre():
    """The first player's unit is read as its centre: its handle from the players' data, the unit through the object headers;
    none for no unit or an object that is not there."""
    mem = ScriptMemory()
    w, d = watcher_of(mem, **{"g_player_records": 0x410000, memory.UNIT_HEADERS: 0x410010})
    mem.word(0x410000 + d, 0x600000)            # the players' pool
    mem.word(0x600000 + 0x44, 0x610000)         # its data: the first player
    mem.word(0x410010 + d, 0x620000)            # the object headers' pool
    mem.word(0x620000 + 0x44, 0x630000)
    mem.put(0x640000 + 0x30, struct.pack("<3f", 1.5, -2.0, 3.25))
    spec = memory.watch_specs(["player"])[0][0]
    for handle, want in ((0x12ab00cd, None), (0x7fff00cd, [1.5, -2.0, 3.25]), (-1, None)):
        mem.word(0x610000 + 0x2c, handle)
        if want:
            mem.word(0x630000 + 12 * 0xcd + 8, 0x640000)
        assert w.value(spec) == want, (hex(handle & 0xffffffff), w.value(spec))


@check
def watch_record_steps():
    """A spec's record steps: an object's data and header, a device group and a tag's data, each from a handle or index read at
    the address; -1 or an unread record reads nothing."""
    got, bad = memory.watch_specs(["g_n->0x74c@0x140:f32", "g_n->0x74c@0x13c%4:f32", "g_n->0x74c#2:u8",
                                "g_n->0x74c@0!0xc8:f32", "g_n->0x74c@0x13c%2:u16", "g_n->0x74c$4", "g_n@:f32"])
    assert bad == ["g_n->0x74c$4", "g_n@:f32"] and len(got) == 5, (got, bad)
    assert got[1][2] == [("->", 0x74c), ("@", 0x13c), ("%", 4)], got[1]
    mem = ScriptMemory()
    w, d = watcher_of(mem, g_n=0x410000, g_object_headers=0x410010, g_device_groups=0x410020, g_tag_instances=0x410030)
    mem.word(0x410000 + d, 0x500000)            # the object-name table
    mem.word(0x500000 + 0x74c, 0x00120007)      # name 467: object 7
    mem.word(0x410010 + d, 0x620000)            # the object headers' pool
    mem.word(0x620000 + 0x44, 0x630000)
    mem.put(0x630000 + 12 * 7, struct.pack("<hBBI", 0x12, 0x03, 7, 0))
    mem.word(0x630000 + 12 * 7 + 8, 0x640000)   # object 7's data
    mem.word(0x640000, 0x00340002)              # its definition: tag 2
    mem.word(0x640000 + 0x13c, 0x00560003)      # its group: 3
    mem.put(0x640000 + 0x140, struct.pack("<f", 0.75))
    mem.word(0x410020 + d, 0x650000)            # the device groups' pool
    mem.word(0x650000 + 0x44, 0x660000)
    mem.put(0x660000 + 12 * 3, struct.pack("<hHff", 0x56, 2, 0.0, 0.5))
    mem.word(0x410030 + d, 0x670000)            # the tag table (no pool)
    mem.word(0x670000 + 16 * 2 + 8, 0x680000)   # tag 2's data
    mem.put(0x680000 + 0xc8, struct.pack("<f", 1.25))
    assert [w.value(g) for g in got] == [0.75, 0.0, 3, 1.25, 2], [w.value(g) for g in got]
    mem.word(0x640000 + 0x13c, 0xffffffff)      # no group
    assert w.value(got[1]) is None and w.value(got[0]) == 0.75
    mem.word(0x500000 + 0x74c, 0xffffffff)      # no object of that name
    assert [w.value(g) for g in got] == [None] * 5
    mem.word(0x500000 + 0x74c, 0x00120009)      # an object whose header holds nothing
    assert w.value(got[0]) is None and w.value(got[2]) is None
    mem.word(0x500000 + 0x74c, 0x00120007)
    w.addresses["g_tag_instances"] = None       # a map without the tag table
    assert w.value(got[3]) is None and w.value(got[0]) == 0.75
    return "5 values, none read from a record that is not there"


@check
def watch_program_header():
    """A program's header is read from its file, and nothing from a file that is no program."""
    head = bytearray(0x200)
    head[0:2] = b"MZ"
    struct.pack_into("<I", head, 0x3c, 0x80)
    head[0x80:0x84] = b"PE\0\0"
    head[0x84:0x86] = b"\x4c\x01"
    with scratch_folder() as d:
        exe = os.path.join(d, "a.exe")
        with open(exe, "wb") as f:
            f.write(bytes(head))
        at, sig = image.image_header(exe)
        assert at == 0x80 and sig[:6] == b"PE\0\0\x4c\x01" and len(sig) == 60, (at, sig)
        with open(exe, "wb") as f:
            f.write(b"not a program")
        assert image.image_header(exe) == (None, None)


STEPS = ((1, 0, "stick left 0 1 # forward", "left stick 0.00 1.00"), (2, 4, "stick left 0 0", "left stick 0.00 0.00"),
         (3, 4, "stick right 0 1 # up", "right stick 0.00 1.00"), (4, 8, "release", "release"))


def copy_of_two_rounds(folder):
    """A run's script copy with a second script of STEPS (number, second, line, what the pad does), played twice from 10 s on,
    10 s a round."""
    second, copy = os.path.join(folder, "second.txt"), os.path.join(folder, "copy.txt")
    with open(second, "w") as f:
        f.write("# a comment\n" + "".join("%d %s\n" % (at, line) for _, at, line, _ in STEPS))
    pad_scripts.delayed_script(None, 0, copy, 0, {"path": second, "at": 10.0, "length": 10.0, "rounds": 2})
    return copy


def spans_of_two_rounds(copy):
    """The steps' spans in a run that played COPY."""
    line_of = dict(((r, k), n) for n, (r, k, _) in watched.then_steps(copy).items())
    pad = [{"what": "a line of the runtime's own"}] + [
        {"run second": 10.0 * r + at, "line": line_of[(r, k)], "what": what} for r in (1, 2) for k, at, _, what in STEPS]
    return watched.pad_spans(pad, copy)


@check
def watch_script_steps():
    """The second script's steps are found in a run's script copy, numbered in each round, and each has the span up to the next
    one; of steps at the same second only the last has one."""
    with scratch_folder() as d:
        copy = copy_of_two_rounds(d)
        own, spans = watched.then_steps(copy), spans_of_two_rounds(copy)
        with open(copy) as f:
            lines = f.read().splitlines()
    assert sorted(own.values()) == [(r, k, line) for r in (1, 2) for k, _, line, _ in STEPS], own
    for n, (_, _, line) in own.items():
        assert lines[n - 1].split(None, 1)[1] == line, (n, lines[n - 1], line)
    assert [(a, b, o[:2]) for a, b, _, _, o in spans][:4] == [
        (10.0, 14.0, (1, 1)), (14.0, 14.0, (1, 2)), (14.0, 18.0, (1, 3)), (18.0, 20.0, (1, 4))], spans
    return "%d steps in two rounds" % len(own)


def two_rounds_of_samples():
    """A point, a direction and a number read once a second for 30 s: idle to 10 s; the point moves 0.5 a second while the left
    stick is forward, with one jump of 50 in the second round; the direction turns up 5 degrees a second while the right stick
    is up."""
    samples, x, up = [], 1.0, 0.0
    for t in range(0, 30):
        second, phase = t + 0.5, (t + 0.5) % 10
        if second > 10 and phase < 4:
            x += 0.5 + (50.0 if second == 22.5 else 0.0)
        elif second > 10 and phase < 8:
            up += 5.0
        turn = math.radians(up)
        point = [0.0, 0.0, 0.0] if second < 10 else [x, 2.0, 3.0]
        samples.append((second, [point, [math.cos(turn), 0.0, math.sin(turn)], 7]))
    return samples


@check
def watch_values_by_step():
    """What a run's values did in each step's span: a point's path inside it, a direction's turn, the idle reads apart and a
    jump left out; and watch.tsv is read back as it was written."""
    samples = two_rounds_of_samples()
    with scratch_folder() as d:
        spans = spans_of_two_rounds(copy_of_two_rounds(d))
        table = os.path.join(d, "watch.tsv")
        watched.write_watch_table(table, [("p:f32x3",), ("d:f32x3",), ("n:u32",)], samples[:12] + [(40.0, [None] * 3)])
        specs, back = watched.read_watch_table(table)
    w = watched.watch_summary(["p:f32x3", "d:f32x3", "n:u32"], samples, spans, 2, {"image base": "0x400000"})
    p, dr, n = w["specs"]
    assert p["kind"] == "point" and dr["kind"] == "direction" and "kind" not in n, w["specs"]
    assert p["idle"] == 10 and p["read"] == 20 and n["read"] == 30 and n["distinct"] == 1, (p, n)
    assert p["jumps"] == 1 and abs(p["path"] - 0.5 * 6) < 1e-6 and p["moving reads"] == 6, p
    by = dict((e["step"], e) for e in w["second script steps"])
    assert sorted(by) == [1, 3, 4], by
    fwd, look = by[1]["per spec"], by[3]["per spec"]
    assert fwd["p:f32x3"]["moved"] == 2 and fwd["p:f32x3"]["jumps"] == 1 and fwd["d:f32x3"]["turned"] == 0, fwd
    assert look["p:f32x3"]["moved"] == 0 and look["d:f32x3"]["up"] == 2 and \
        abs(look["d:f32x3"]["up-down change, median"] - 15.0) < 0.1, look
    assert by[1]["line"] == "stick left 0 1 # forward", by[1]
    text = "\n".join(watched.watch_text(w))
    assert "| 1 | `stick left 0 1 # forward` | 2 | moved in 2 of 2" in text and "1 jumps left out" in text, text
    assert "(10 of them idle" in text, text
    assert specs == ["p:f32x3", "d:f32x3", "n:u32"] and len(back) == 13 and back[-1] == (40.0, [None] * 3)
    assert back[11][1][0] == [round(samples[11][1][0][0], 4), 2.0, 3.0] and back[11][1][2] == 7, back[11]
    return "3 steps with spans, 13 rows read back"


@check
def watched_run():
    """A whole run with --watch camera: the stand-in Wine maps the image's file as a program would and writes the camera's
    values at the map's address as the second script's sticks play; the harness finds the process by the image's header,
    reads the values from outside while the run goes, writes watch.tsv, and the report gives the forward step a path and the
    view-up step a turn up; --report-only gives the same; a bad spec stops the harness before anything runs."""
    with Stage() as stage:
        status, o, err = capture(stage.argv("--dry-run", "--no-data", "--watch", "camera", "--watch", "g_x:f64"),
                                 stage.env())
        assert status != 0 and "--watch g_x:f64" in err, err
        status, o, err = capture(stage.argv("--dry-run", "--no-data", "--watch", "camera", "--watch-every", "0"),
                                 stage.env())
        assert status != 0 and "--watch-every" in err, err
        assert not os.path.exists(stage.seen), "something ran"
        second = os.path.join(stage.dir, "second.txt")
        with open(second, "w") as f:
            f.write("0 stick left 0 1 # forward\n1.5 stick left 0 0\n1.5 stick right 0 1 # the view up\n"
                    "3 release\n")
        status, o, err = capture(stage.argv("--no-data", "--then", second, "--then-at", "0.5", "--watch", "camera",
                                            "--watch", "g_example", "--watch", "g_no_such_global", "--watch-every",
                                            "0.1", "--seconds", "5", "--name", "watched"),
                                 dict(stage.env("watch"), HALO2_PORT_WINDOWS_SECONDS="4.5"))
        assert status == 0, err + o
        report, text = stage.report("watched"), stage.text("watched")
        w = report["summary"]["watch"]
        assert w["where"]["pid found"] and w["where"]["image base"] and w["missing"] == ["g_no_such_global"], w
        assert report["settings"]["watch"] == ["camera", "g_example", "g_no_such_global"], report["settings"]
        point, direction, example, nothing = w["specs"]
        assert point["kind"] == "point" and direction["kind"] == "direction" and point["read"] >= 4, w["specs"]
        assert example["read"] >= 4 and nothing["read"] == 0, (example, nothing)
        by = dict((e["step"], e) for e in w["second script steps"])
        fwd, look = by[1]["per spec"], by[3]["per spec"]
        assert fwd["g_render_view_storage:f32x3"]["moved"] == 1 and \
            0.5 < fwd["g_render_view_storage:f32x3"]["median"] < 2.0, fwd
        # (on a busy machine a read taken as the forward step ends can fall into this one: 0.05 of ground)
        still = look["g_render_view_storage:f32x3"]
        assert (still["moved"] == 0 or still["most"] < 0.1 * fwd["g_render_view_storage:f32x3"]["median"]) and \
            look["g_render_view_storage+0xc:f32x3"]["up"] == 1, look
        assert "Watched values" in text and "not in the image's map: g_no_such_global" in text, text
        table = os.path.join(stage.out, "watched", "watch.tsv")
        specs, samples = watched.read_watch_table(table)
        assert specs == ["g_render_view_storage:f32x3", "g_render_view_storage+0xc:f32x3", "g_example",
                         "g_no_such_global"] and len(samples) >= 8, (specs, len(samples))
        status, o, err = capture(stage.argv("--no-data", "--report-only", "--name", "watched"), stage.env())
        assert status == 0, err + o
        again = stage.report("watched")["summary"]["watch"]
        def counts(steps):
            return [(e["step"], e["line"], e["spans"], sorted((k, c.get("moved"), c.get("up"), c["spans read"])
                                                              for k, c in e["per spec"].items())) for e in steps]
        assert counts(again["second script steps"]) == counts(w["second script steps"]) and \
            again["missing"] == w["missing"] and again["where"] == w["where"], \
            "--report-only sums the reads up otherwise: %r against the run's %r" % (
                [counts(again["second script steps"]), again["missing"], again["where"]],
                [counts(w["second script steps"]), w["missing"], w["where"]])
    return "%d reads, the forward step moved %.2f, the view-up step turned %+.1f degrees" % (
        len(samples), fwd["g_render_view_storage:f32x3"]["median"],
        look["g_render_view_storage+0xc:f32x3"]["up-down change, median"])


@check
def address_room():
    """The addresses a run's process holds and its largest free piece, by its own list of them (this process's: one whose
    first 4 GB are free but for what lies there), a row each ROOM_EVERY seconds, the lowest in the report's summary; a
    process that is gone adds none."""
    held, free = room.read_room(os.getpid())
    assert held >= 0 and 0 < free <= 4096 and room.read_room(2 ** 30) is None, (held, free)
    with scratch_folder() as folder:
        path, got = os.path.join(folder, "room.tsv"), iter([(10, 900), None, (30, 300), (20, 500)])
        log = room.RoomLog(path, lambda pid: next(got))
        assert log.summary() is None
        log.poll(None, 1.0)
        for second in (2.0, 30.0, 62.0, 122.5, 150.0, 190.0):
            log.poll(7, second)
        with open(path) as f:
            rows = [line.rstrip("\n").split("\t") for line in f]
    assert rows[1:] == [["2.0", "10", "900"], ["122.5", "30", "300"], ["190.0", "20", "500"]] and len(rows[0]) == 3, rows
    assert log.summary() == {"reads": 3, "lowest": [122.5, 30, 300], "last": [190.0, 20, 500]}, log.summary()
    return "this process: %d MB held, %d MB free in one piece" % (held, free)
