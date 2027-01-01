#!/usr/bin/env python3
"""The game and the port, compiled and linked into one program for Linux and, with --windows, for Windows.

    python3 port/link.py --compiler clang --game-opt 2 --port-opt 3 --tag work --reuse     # player build optimizations
    python3 port/link.py --compiler clang --tag work --reuse --run                         # link it and run it
    python3 port/link.py --compiler clang --tag work --windows                             # both systems' programs
    python3 port/link.py --check-tools                                                     # what it needs on this PC

By default the build takes every game file, port/*/*.c and port/*/*.cpp. It excludes port tests and their helpers.
The Linux program (image-run.elf), summary.txt and reports such as undefined.tsv go under build/port/<tag>/.
Windows programs go in its windows/ subfolder.

The functions below show the build order. The steps live in port/linker/."""

import os
import sys
from pathlib import Path

sys.dont_write_bytecode = True                  # no compiled copies are left beside the port's programs
if str(Path(__file__).resolve().parent) not in sys.path:
    sys.path.append(str(Path(__file__).resolve().parent))

from linker import (
    agreement, code_lists, compare, definitions, doubled, game_files, host, host_link, inline_units, joined_names,
    link_copies, linux_names, options, own_copies, replacements, report, run_program, runtime_calls, start_again,
    state, tools_needed, type_check,
    undefined, windows_link
)

# What the port's other programs take from here.
from linker.commands import (
    GAME_OPT_FLAGS, MEMBER_TABLES_DEFINE, MEMBER_TABLES_FILE, PORT_C_FLAGS, folder_c_command, game_command, load_probe
)
from linker.common import delete, find_tool
from linker.leftovers import other_files
from linker.port_files import port_link_files, port_object_stem
from linker.runtime_calls import WORK_COUNTER, WORK_ENTRY, sound_work_call
from linker.sample_report import write_samples
from linker.scripts import (
    GAME_TIME_OFFSET, HS_NODE_SIZE, HS_SCENARIO_SCRIPT_COUNT, HS_SCENARIO_SCRIPTS, HS_SCRIPT_SIZE, HS_SCRIPT_TYPE,
    HS_THREAD_KINDS, HS_THREAD_SIZE, HS_THREAD_STACK, POOL_DATA, POOL_HIGH_WATER, POOL_SIZE, SCENARIO_GLOBAL,
    SCRIPT_GLOBALS,
    ScriptBodies, sleep_words
)
from linker.windows_objects import windows_map
from linker.windows_places import WINDOWS_PLACES_FILE_SETTING, WindowsPlaceRequests
from linker.windows_samples import WindowsSampler, windows_progress_fields
from linker.wine import (
    WINDOWS_DESKTOP_SIZE, WINDOWS_DESKTOP_SIZE_RE, WINDOWS_DESKTOP_UNSET, child_subreaper, windows_desktop_start,
    windows_desktop_status, windows_image_process
)


def link_objects(link):
    """Prepare the objects for the Linux linker and find unresolved symbols.
    main() calls host_link.link_program later to build the runnable program."""
    link.host = host.Host()
    inline_units.keep_inline_functions(link)
    link_copies.read_objects(link)
    linux_names.bridge_names(link)
    runtime_calls.point_runtime_calls(link)
    replacements.mark_replaced(link)
    link_copies.name_for_the_linkers(link)
    own_copies.keep_own_copies(link)
    runtime_calls.count_sound_work(link)
    link_copies.copy_objects(link)
    doubled.choose_definitions(link)
    joined_names.list_past(link)
    joined_names.join_names(link)

    # Link the objects alone to read what the program defines, then with the host libraries to see
    # which names are missing.
    host_link.link_plain(link)
    host_link.link_with_libraries(link)
    undefined.index_symbols(link)
    doubled.find_lacking(link)
    undefined.group_missing(link)
    host_link.check_groups(link)


def list_findings(link):
    """Write the reports and collect their summary lines.
    The alignment, joined name and replacement checks use the last available stage of the Linux link."""
    image = next((file for file in (link.program_file, link.out / "image-host.elf", link.out / "image.elf")
                  if file.exists()), None)
    definitions.list_port_definitions(link)
    definitions.list_duplicates(link)
    definitions.check_alignment(link, image)
    type_check.list_type_clashes(link)

    # A name is new if names_known.tsv omits it or lists fewer forms than the build finds.
    new = agreement.list_bodies(link)
    loops = code_lists.list_loops(link)
    if link.args.reach:
        code_lists.list_reach(link)
        new += agreement.list_signatures(link)
    link.record["names_new"] = new
    compare.compare(link, loops)
    joined_names.check_joined(link, image)
    replacements.list_replaced(link, image)
    runtime_calls.list_runtime_calls(link)
    doubled.list_doubled_and_missing(link)
    host_link.say_links(link)
    report.say_port_files(link)


def main():
    args = options.read_options()
    if args.check_tools:
        return tools_needed.list_tools(args)
    link = state.open_link(args)
    if args.no_host_link:
        # Neither skipped link replaces its old image. The checks look for both images. --run looks for image-run.elf.
        program = link.out / "image-run.elf"
        delete(link.out / "image-host.elf", program, link.out / (program.name + host_link.DEBUG_FILE_SUFFIX))

    # With --reuse --run, an unchanged program can start while the build checks its inputs.
    # run_program below follows that process if it has already started.
    start_again.start_early(link)
    game_files.compile_files(link)
    start_again.check_early(link)
    report.note_left_out(link)
    if not link.built:
        sys.exit("port/link.py: no game file compiled, so there is nothing to link (%s)" % (link.out / "obj"))
    link_objects(link)
    windows_link.link_windows(link)
    start_again.check_changes(link)
    host_link.link_program(link)
    start_again.leave_record(link)
    run_program.run_program(link)
    list_findings(link)
    return report.finish(link)


if __name__ == "__main__":
    try:
        sys.exit(main())
    except FileNotFoundError as e:
        # Give a short diagnostic for a missing name without a slash, presumed to be a command.
        if e.filename and os.sep not in str(e.filename) and not os.path.exists(str(e.filename)):
            sys.exit("port/link.py: stopped: the program %s is not installed (or not on the PATH); "
                     "--check-tools with the same options lists what this link needs" % e.filename)
        raise
    finally:
        for early in start_again.EARLY:
            early.end()
