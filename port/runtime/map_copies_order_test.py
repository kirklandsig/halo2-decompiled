"""Search map copies and restarts on 64-bit Linux.

Startup compares full headers marked "daeh", ignoring path and copy time.
The player's files stay untouched. A stopped copy must be safe to replace,
even after quitting. Check that the awaited map goes first, a single error
costs one retry on a fresh load and the loading loop ends.

Steps request a background copy, advance to a transfer, flush or idle
worker, stop, load a map, fail a read, write or flush, simulate a full disk
or restart with the same or changed files. The search in map_copies_test_search.h
uses the game's requests, slot choice and copy worker with small buffers.
Its table of shortest orders must match even when a limitation goes away.

    python3 -B port/runtime/map_copies_order_test.py
"""
from pathlib import Path
import subprocess
import tempfile


def game(folder):
    """Bring just the copier to the native host. Keep on-disk longs four
    bytes wide, and leave longs carrying pointers at the host width.
    """
    def source(name, start="", end=""):
        text = Path(name).read_text()
        if start:
            text = text[text.index(start):]
        if end:
            text = text[:text.index(end)]
        return "\n".join(line for line in text.splitlines() if not line.startswith("#include")) + "\n"

    def header(name):
        return source("include/maps/" + name + ".h")

    def unit(name, *args):
        return source("src/maps/" + name + ".cpp", *args)

    layout = source("include/maps/map_tags_and_load_progress.h", "enum { k_cache_header_version", "/* The tag index")
    globals_ = header("cache_copy_globals")
    first = globals_.index("struct s_copy_header_view\n")
    last = globals_.index("CHECK_SIZE(s_copy_header_view")
    (folder / "records.h").write_text(
        header("cache_file_slots") + layout.replace("long ", "int ") +
        globals_[:first] + globals_[first:last].replace("long ", "int ") + globals_[last:] +
        "struct s_cache_file { s_file_handle handle; s_copy_header_view header; };\n" +
        header("cache_file_table") +
        unit("loading", "struct s_map_load_request", "char const *g_map_shared_path"))
    slots = unit("cache_file_slots").replace("(s_copy_header_view const *)file->header", "&file->header")
    slots = slots.replace("goto done;", "return result;")
    (folder / "wait.h").write_text(header("map_copy_pace") +
                                   unit("loading", "void map_load_request_update(void)\n{", "// Returns whether the copier") +
                                   unit("loading", "static inline long cache_copy_priority_inlined",
                                        "// Reports whether the map copy is missing"))
    (folder / "worker.h").write_text(
        unit("cache_file_size_limits") +
        unit("map_tags_and_load_progress", "bool cache_header_verify(", "extern long g_loaded_scenario_datum") +
        slots[:slots.index("char const *g_map_slot_suffix")] + slots[slots.index("/* Returns a pointer to the copy time"):] +
        unit("cache_copy_requests").replace("(s_copy_header_view const *)g_cache_file_table.files[index].header",
                                            "&g_cache_file_table.files[index].header") +
        unit("cache_copy_state_machine", "s_cache_copy_globals g_cache_copy_globals;")
        .replace("0x40000", "16").replace("0x100000", "32"))


if __name__ == "__main__":
    Path("build").mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir="build") as tmp:
        folder = Path(tmp)
        game(folder)
        flags = ["-O2", "-ffunction-sections", "-Wno-ignored-attributes", "-Iport/runtime"]
        subprocess.run(["clang", *flags, "-Iport/platform", "-x", "c", "-c", "port/runtime/map_copies_test_host.h",
                        "-o", folder / "host.o"], check=True)
        subprocess.run(["clang++", *flags, "-fms-extensions", "-Iinclude/maps", "-I", folder, "-x", "c++",
                        "port/runtime/map_copies_test_search.h", "-x", "none", folder / "host.o",
                        "-Wl,--gc-sections", "-pthread", "-o", folder / "search"], check=True)
        raise SystemExit(subprocess.run(["./search"], cwd=folder, timeout=20).returncode)
