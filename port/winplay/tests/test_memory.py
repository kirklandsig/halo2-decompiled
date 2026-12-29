"""port/winplay/tests/test_memory.py checks how the harness reads the running program's memory and reports
what changes. Start with watch_spec_forms for memory addresses and watch_values_by_step for matching samples
to gamepad actions. address_room checks how much address space remains free below 4 GB."""

import io
import math
import os
import struct

from winplay import carriers, image, memory, options, pad_scripts, plan, room, watched
from winplay.tests.support import capture, check, scratch_folder
from winplay.tests.stage import Stage
from winplay.tests.worlds import ScriptMemory
from winplay.tests.test_faults import MACHINE_AT, PE_AT, windows_header


# Keep the simulated records independent of the watch reader's stride and pointer lookup.
OBJECT_HEADER_SIZE, OBJECT_DATA_OFFSET = 12, 8
DEVICE_GROUP_SIZE = 12
TAG_SIZE, TAG_DATA_OFFSET = 16, 8


def watcher_of(mem, **addresses):
    """Return a Watcher for mem and the offset to add to map addresses when the image loads at 0x10000000."""
    w = memory.Watcher.__new__(memory.Watcher)
    w.mem, w.base, w.addresses = mem, 0x10000000, addresses
    return w, w.base - image.IMAGE_BASE


@check
def watch_and_plan_reads():
    """Both readers reject short or failed reads. Only the planner can start at offset zero."""
    data = io.BytesIO(b"abc")
    watcher, _ = watcher_of(data)
    planner = plan.Memory.__new__(plan.Memory)
    planner.file = data
    assert planner.bytes(0, 1) == b"a" and watcher.read_at(0, 1) is None
    for read in (watcher.read_at, planner.bytes):
        assert read(1, 2) == b"bc" and read(3, 0) == b""
        assert read(1, 3) is None and read(-1, 1) is None and read(1 << 100, 1) is None
    data.close()
    assert watcher.read_at(1, 1) is None and planner.bytes(1, 1) is None


@check
def watch_spec_forms():
    """Checks how --watch parses specifications and finds globals in the image's map.
    Camera expands to two watches and player and sound-work to one each. The parser rejects malformed specifications
    and unknown types. The map lookup matches complete C and C++ symbol names."""
    got, bad = memory.watch_specs(["camera", "g_x->0x44+8:u16", "g_x:f64", "g x"])
    assert [g[0] for g in got] == ["g_render_view_storage:f32x3", "g_render_view_storage+0xc:f32x3",
                                   "g_x->0x44+8:u16"] and bad == ["g_x:f64", "g x"], (got, bad)
    assert got[2][2] == [("->", 0x44), ("+", 8)] and got[2][3] == "u16", got[2]
    assert memory.watch_specs([" g_x ", " g_x:bad ", " g_y+0 "]) == (
        [("g_x", "g_x", [], "u32"), ("g_y+0", "g_y", [("+", 0)], "u32")], [" g_x:bad "])
    for name, spec in (("player", "g_player_records->0x44->0x2c:unit"), ("sound-work", "port_link_work_calls:u32")):
        got, bad = memory.watch_specs([name])
        assert [g[0] for g in got] == [spec] and not bad, got
    rows = [(0x401000, "?g_xy@@3HA"), (0x402000, "?g_x@@3Us_x@@A"), (0x403000, "_g_c"), (0x404000, "?g_x2@@3HA"),
            (0x405000, "_port_link_work_calls")]
    found = [image.symbol_address(rows, name) for name in ("g_x", "g_c", "port_link_work_calls", "g_y")]
    assert found == [0x402000, 0x403000, 0x405000, None], found
    return "4 specs, 3 addresses"


@check
def watch_syntax():
    """The help and the refusal of an unknown step list every step that a watch can have. A watch may have all six, with
    decimal and hex offsets. A step without an offset, one whose hex offset has no digits and one below 0 are refused."""
    syntax = "NAME[+OFFSET|->OFFSET|@OFFSET|#OFFSET|%OFFSET|!OFFSET...][:KIND]"
    parser = options.parser("")
    assert syntax + "|camera|player|sound-work" in parser.format_help()
    args = parser.parse_args(["--watch", "g_x$0"])
    try:
        options.check_watch(args)
    except SystemExit as error:
        assert syntax in str(error)
    else:
        raise AssertionError("unknown operator accepted")
    specs, bad = memory.watch_specs(["g_x+0->0xB@2#3%4!5", "g_x!", "g_x+0x", "g_x->-1"])
    assert bad == ["g_x!", "g_x+0x", "g_x->-1"]
    assert specs[0][2] == [("+", 0), ("->", 11), ("@", 2), ("#", 3), ("%", 4), ("!", 5)]


@check
def watch_unit_center():
    """The first player's unit is read as its center: its handle from the players' data, the unit through the object headers;
    none for no unit or an object that is not there."""
    mem = ScriptMemory()
    w, shift = watcher_of(mem, **{"g_player_records": 0x410000, memory.OBJECT_HEADERS: 0x410010})
    mem.word(0x410000 + shift, 0x600000)        # the players' pool
    mem.word(0x600000 + memory.POOL_DATA, 0x610000)  # its data: the first player
    mem.word(0x410010 + shift, 0x620000)        # the object headers' pool
    mem.word(0x620000 + memory.POOL_DATA, 0x630000)
    mem.put(0x640000 + memory.UNIT_CENTER, struct.pack("<3f", 1.5, -2.0, 3.25))
    spec = memory.watch_specs(["player"])[0][0]
    for handle, want in ((0x12ab00cd, None), (0x7fff00cd, [1.5, -2.0, 3.25]), (-1, None)):
        mem.word(0x610000 + 0x2c, handle)
        if want:
            mem.word(0x630000 + OBJECT_HEADER_SIZE * 0xcd + OBJECT_DATA_OFFSET, 0x640000)
        assert w.value(spec) == want, (hex(handle & 0xffffffff), w.value(spec))


@check
def watch_record_steps():
    """Follow a handle or index to object data (@), an object header (#), a device group (%) or tag data (!).
    A missing handle, record or table gives None."""
    got, bad = memory.watch_specs(["g_n->0x74c@0x140:f32", "g_n->0x74c@0x13c%4:f32", "g_n->0x74c#2:u8",
                                "g_n->0x74c@0!0xc8:f32", "g_n->0x74c@0x13c%2:u16", "g_n->0x74c$4", "g_n@:f32"])
    assert bad == ["g_n->0x74c$4", "g_n@:f32"] and len(got) == 5, (got, bad)
    assert got[1][2] == [("->", 0x74c), ("@", 0x13c), ("%", 4)], got[1]
    mem = ScriptMemory()
    w, shift = watcher_of(mem, g_n=0x410000, g_object_headers=0x410010, g_device_groups=0x410020, g_tag_instances=0x410030)
    mem.word(0x410000 + shift, 0x500000)        # the object-name table
    mem.word(0x500000 + 0x74c, 0x00120007)      # name 467: object 7
    mem.word(0x410010 + shift, 0x620000)        # the object headers' pool
    mem.word(0x620000 + memory.POOL_DATA, 0x630000)
    header = 0x630000 + OBJECT_HEADER_SIZE * 7
    mem.put(header, struct.pack("<hBBI", 0x12, 0x03, 7, 0))
    mem.word(header + OBJECT_DATA_OFFSET, 0x640000)   # object 7's data
    mem.word(0x640000, 0x00340002)              # its definition: tag 2
    mem.word(0x640000 + 0x13c, 0x00560003)      # its group: 3
    mem.put(0x640000 + 0x140, struct.pack("<f", 0.75))
    mem.word(0x410020 + shift, 0x650000)        # the device groups' pool
    mem.word(0x650000 + memory.POOL_DATA, 0x660000)
    mem.put(0x660000 + DEVICE_GROUP_SIZE * 3, struct.pack("<hHff", 0x56, 2, 0.0, 0.5))
    mem.word(0x410030 + shift, 0x670000)        # the tag table (no pool)
    mem.word(0x670000 + TAG_SIZE * 2 + TAG_DATA_OFFSET, 0x680000)   # tag 2's data
    mem.put(0x680000 + 0xc8, struct.pack("<f", 1.25))
    reader = carriers.Reader(w)
    for handle, expected in ((0x00340002, 0x680000), (-1, None), (None, None), (3, None)):
        assert reader.definition(0x670000, handle) == w.record("!", handle) == expected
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
def watch_object_headers():
    """The pool scan and the handle lookup agree on the second slot after an empty one."""
    mem = ScriptMemory()
    watcher, shift = watcher_of(mem, g_object_headers=0x410000)
    mem.word(0x410000 + shift, 0x620000)
    mem.put(0x620000, bytes(memory.POOL_DATA + 4))
    mem.word(0x620000 + memory.POOL_DATA, 0x630000)
    mem.word(0x620000 + memory.POOL_MAXIMUM, 3)
    mem.word(0x620000 + memory.POOL_HIGH_WATER, 2)
    mem.put(0x630000, bytes(OBJECT_HEADER_SIZE) + struct.pack("<hBBII", 7, 3, 1, 0, 0x640000))
    assert watcher.objects() == [(1, 1, 0x640000)]
    assert watcher.object_type(1) == 1 and watcher.object_address(1) == 0x640000
    assert watcher.objects(most=1) == []


@check
def watch_program_header():
    """Check the signature the watcher matches against memory and the empty result for a file without a valid header.
    image_header_boundaries in test_image checks how far into a file the reader searches."""
    head = windows_header(0x200)
    head[MACHINE_AT:MACHINE_AT + 2] = b"\x4c\x01"
    with scratch_folder() as d:
        exe = os.path.join(d, "a.exe")
        with open(exe, "wb") as f:
            f.write(head)
        at, sig = image.image_header(exe)
        assert at == PE_AT and sig[:6] == b"PE\0\0\x4c\x01" and len(sig) == 60, (at, sig)
        with open(exe, "wb") as f:
            f.write(b"not a program")
        assert image.image_header(exe) == (None, None)


# Each step: (its number, its second in the round, its script line, what the runtime notes of it).
STEPS = ((1, 0, "stick left 0 1 # forward", "left stick 0.00 1.00"), (2, 4, "stick left 0 0", "left stick 0.00 0.00"),
         (3, 4, "stick right 0 1 # up", "right stick 0.00 1.00"), (4, 8, "release", "release"))


def copy_of_two_rounds(folder):
    """Write and return the path to a script copy that plays STEPS twice from 10 s on, 10 s a round."""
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
    """Find the second script's steps in the run's copy and restart their numbering each round.
    Each span but the last ends at the next step. Steps at the same time give zero-length spans until the last one."""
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
    """Return 30 one-second samples of a point, a direction and a constant.
    After 10 idle seconds, each round moves the point 0.5 per second, then tilts the view up 5 degrees
    per second. The second round adds a jump of 50."""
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


def movement_and_look(summary):
    """Index the second script's steps and return them with the per-watch results for moving and looking up."""
    steps = {entry["step"]: entry for entry in summary["second script steps"]}
    return steps, steps[1]["per spec"], steps[3]["per spec"]


def watch_totals(summary):
    """Collect step counts, missing names and process location for comparison with a rebuilt report."""
    steps = []
    for entry in summary["second script steps"]:
        counts = []
        for name, values in sorted(entry["per spec"].items()):
            counts.append((name, values.get("moved"), values.get("up"), values["spans read"]))
        steps.append((entry["step"], entry["line"], entry["spans"], counts))
    return [steps, summary["missing"], summary["where"]]


@check
def watch_values_by_step():
    """Check the summary of watched values for second-script steps with completed spans of at least one second.
    It gives a point's path and a direction's turn inside the step's span. Idle reads are counted apart, and a
    jump is left out of the path. Check too that watch.tsv is read back as it was written."""
    samples = two_rounds_of_samples()
    with scratch_folder() as d:
        spans = spans_of_two_rounds(copy_of_two_rounds(d))
        table = os.path.join(d, "watch.tsv")
        watched.write_watch_table(table, [("p:f32x3",), ("d:f32x3",), ("n:u32",)], samples[:12] + [(40.0, [None] * 3)])
        specs, back = watched.read_watch_table(table)
    summary = watched.watch_summary(["p:f32x3", "d:f32x3", "n:u32"], samples, spans, 2, {"image base": "0x400000"})
    p, dr, n = summary["specs"]
    assert p["kind"] == "point" and dr["kind"] == "direction" and "kind" not in n, summary["specs"]
    assert p["idle"] == 10 and p["read"] == 20 and n["read"] == 30 and n["distinct"] == 1 and "idle" not in n, (p, n)
    assert p["jumps"] == 1 and abs(p["path"] - 0.5 * 6) < 1e-6 and p["moving reads"] == 6, p
    steps, fwd, look = movement_and_look(summary)
    assert sorted(steps) == [1, 3, 4], steps
    assert fwd["p:f32x3"]["moved"] == 2 and fwd["p:f32x3"]["jumps"] == 1 and fwd["d:f32x3"]["turned"] == 0, fwd
    assert look["p:f32x3"]["moved"] == 0 and look["d:f32x3"]["up"] == 2 and \
        abs(look["d:f32x3"]["up-down change, median"] - 15.0) < 0.1, look
    assert steps[1]["line"] == "stick left 0 1 # forward", steps
    totals, missing, where = watch_totals(dict(summary, missing=["absent"]))
    assert totals[0] == (1, steps[1]["line"], 2, [("d:f32x3", None, 0, 2), ("p:f32x3", 2, None, 2)]), totals
    assert missing == ["absent"] and where == {"image base": "0x400000"}, (missing, where)
    text = "\n".join(watched.watch_text(summary))
    assert "| 1 | `stick left 0 1 # forward` | 2 | moved in 2 of 2" in text and "1 jumps left out" in text, text
    assert "(10 of them idle" in text, text
    assert specs == ["p:f32x3", "d:f32x3", "n:u32"] and len(back) == 13 and back[-1] == (40.0, [None] * 3)
    assert back[11][1][0] == [round(samples[11][1][0][0], 4), 2.0, 3.0] and back[11][1][2] == 7, back[11]
    return "3 steps with spans, 13 rows read back"


@check
def watched_run():
    """Checks a whole run with --watch camera against the stand-in Wine and compares its report with --report-only.
    The harness rejects invalid options before launch, finds the process by its image header and records the camera
    in watch.tsv. The report shows forward movement, upward tilt and missing globals."""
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
        summary = report["summary"]["watch"]
        where = summary["where"]
        assert where["pid found"] and where["image base"] and summary["missing"] == ["g_no_such_global"], summary
        assert report["settings"]["watch"] == ["camera", "g_example", "g_no_such_global"], report["settings"]
        point, direction, example, nothing = summary["specs"]
        assert point["kind"] == "point" and direction["kind"] == "direction" and point["read"] >= 4, summary["specs"]
        assert example["read"] >= 4 and nothing["read"] == 0, (example, nothing)
        _, fwd, look = movement_and_look(summary)
        assert fwd["g_render_view_storage:f32x3"]["moved"] == 1 and \
            0.5 < fwd["g_render_view_storage:f32x3"]["median"] < 2.0, fwd
        # A late sample can put the last bit of forward movement in the step that tilts the view.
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
        original = watch_totals(summary)
        rebuilt = watch_totals(stage.report("watched")["summary"]["watch"])
        assert rebuilt == original, "--report-only sums the reads up otherwise: %r against the run's %r" % (rebuilt, original)
    return "%d reads, the forward step moved %.2f, the view-up step turned %+.1f degrees" % (
        len(samples), fwd["g_render_view_storage:f32x3"]["median"],
        look["g_render_view_storage+0xc:f32x3"]["up-down change, median"])


@check
def address_room():
    """Read this process's mapped space and largest free block below 4 GB.
    Check that RoomLog samples at ROOM_EVERY intervals, skips failed reads and reports the sample
    with the smallest of the largest free blocks."""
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
