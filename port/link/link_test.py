#!/usr/bin/env python3
"""port/link/link_test.py: a check of port/link.py's run machinery.

It compiles one small file as a game file is compiled (port/link.py's
command for the chosen compiler), calling functions nothing defines with
every calling convention the game uses, reads the stack pointer around each
call, and links it with port/link.py's generated stand-ins three times:

  through  every stand-in reports its first call and returns zero; the
           stack pointer must be the same after each call as before it (a
           stand-in pops its arguments as its convention does), and the
           calls must be reported once each, in order
  stop     the first call stops the run with port/link.py's exit status and
           names the function and its caller
  fault    a read of a global nothing defines faults; the stand-ins'
           handler reports the signal, the address 0 and the processor's
           error code, which port/link.py's fault_note reads as a read
           (and, with the globals left at 0, names them)
  chain    a null write under a function whose frame is 2 KB: the fault
           report's stack words end inside that frame, and the frame
           pointer chain the handler follows names every caller up to main
  overflow a stack overflow: the
           main thread's stack limited to 1 MB and given an alternate
           signal stack (as the port runtime gives its threads one), a
           function with 1,000-byte frames calls itself until the stack is
           used up: the handler runs on that stack and reports the fault
           whole (its stack words from the page past the missing one, the
           frame pointer chain, fault_note's "a stack overflow"); with no
           alternate stack the run still ends by the signal with no report
  globals  the same read with port/link.py's zero-filled stand-ins for the
           missing globals, sized from their declarations (a plain one by
           sizeof, an array declared without a bound by its element, one
           whose type the first file leaves incomplete in the next file
           that uses it): the read gives zero and the run ends normally;
           then a write 0x14 bytes past a pointer the program holds as zero
           faults, and fault_note names it a write past a null pointer, not
           a missing global (none is left at 0 in that image)
  objects  in the run that goes through, the creating calls (an argument
           declared as a pointer to a pointer, on the stack or in a
           register) hand back fresh zero-filled blocks (--fake-objects)
  names    two classes' member functions of one name, defined in two
           objects, stay two functions in the link (every run checks it
           first): GNU ld reads the Microsoft names '?f@a@@QAEJXZ' and
           '?f@b@@QAEJXZ' (no parameters) as versions of one symbol '?f', so
           the two clash (and with --allow-multiple-definition one takes
           every call);
           port/link.py links renamed copies of the objects
  time     a run still going at the time limit is stopped by a signal the
           stand-ins' handler reports, with where the run was; and a run
           waiting in a system call at the time limit: port/link.py's
           snapshot of its threads shows the main thread waiting, with the
           caller (main) on its stack
  traps    a fault with no address, named from the faulting instruction:
           the compiler's trap for unreachable code (ud2, an invalid
           instruction) and an aligned SSE store to an address that is not
           16-byte aligned (a general protection fault), whose operand's
           address is named from the registers the handler reports: the
           global it falls in, and how far past a 16-byte boundary
  abort    a run that stops itself (abort, signal 6) after the port
           runtime's refusal of a release: the handler reports it as it
           does a fault; the refused address is named as the image's global
           and the caller as the image's function, and where it stopped
           (outside the image's code) by the run's memory map
  stopped  a main thread still running at the time limit, read again with
           the run stopped: where it was
  sample   a run sampled while it goes (--sample): the main thread, three
           calls deep and running, read with the run stopped each time: its
           place and its call chain, innermost first, with no stale entry;
           and the game's script threads, from a stand-in laid out as the
           game's headers lay out the script runtime: the game time, the
           sleeping thread, its script and the function its frame evaluates;
           and the watched values (--watch): a field through a global's
           pointer, a global's own value, and a name the image lacks; and
           the scenario's scripts by index (--script-body 0,1,2,5):
           three bodies read whole once each, script 5 never (past
           the scenario's three), script 1 under its name
  runline  the port runtime's stack overflow line with no run: read, with
           a kept stack's ends and without; a fault below the stack pointer (a large frame's probe)
           named a stack overflow by it, one in the stack pointer's page
           given the runtime's stack ends too, another address's line not
           taken
  stacklimit --stack-limit with no game run: a shell run as
           the run image is gets the limit asked for, link.py keeps its
           own, and the option is refused without --run or under the least
  bodies   --script-body from a made-up memory: every script
           and some by index; a body that reads the same is neither walked
           nor written again, one with a new constant is written again; a
           real, a long, a call by its evaluator's name, a script call;
           a sample before the scenario is set up reads nothing; each body
           under its script's name (a byte outside printable
           ASCII escaped, none for an empty name)
  alignment every global keeps its object's alignment in the image
           (port/link.py's alignment.tsv), a 16-byte aligned one listed
  settings the script's start with every setting of the port's that names
           a drive, a root or a file set to a folder that is not its own:
           no program the checks start gets one of them, and
           each gets the script's own root; a program started with no
           root, or with the player's, is refused (port/test_settings.py)
  network  which runs are on the network: none with no window unless a
           setting of the network's is given, and a game in a window
  files    port/link.py's file trace (--trace-files): a traced run's opens
           of files in its drive folders, by drive, with failed opens and
           opens for writing (skipped without strace)
  exit     port/link/start.cpp's end of a run: the game's main exits with a
           status after registering an exit-time function; the status
           stays, that function runs (as the runtime's own, which stops
           the gamepad's motors, is registered and runs), and a static
           object's destructor (which the console never runs) does not;
           with a plain main it does (the control)
  timeend  the end of a run at the time limit (port/link/time_limit.c):
           a game file whose main registers an exit-time
           function and spins, or sleeps in a system call, linked with
           start.cpp, the stand-ins and time_limit.c and run with a 2 s
           limit: the handler reports the signal, then the run ends through
           exit with link.py's TIME_STATUS, the exit-time function runs and
           the static destructor does not; without time_limit.c (the
           control) it ends at the handler with the stop status and
           neither runs. Ctrl+C: the spinning run with a 60 s
           limit gets SIGINT 1.5 s in, as a terminal sends it to the run
           and to link.py: the run ignores it, link.py's run_image takes it
           and the run ends the same way, through exit with TIME_STATUS,
           its exit-time function run, within seconds. With a graphics
           backend's end in the link, exit calls it once, before the
           exit-time function
  signalend a signal from outside (time_limit.c's handler and
           start.cpp's end of a run): the same game file, run straight from
           here with the signals at their default action: Ctrl+C and a
           hang-up (with the stand-ins) and a termination request (without
           them) end the run through exit (the thread's line, the
           exit-time function run, the static destructor not) and then by
           the same signal; the stand-ins' termination request keeps the
           time limit's way, and so does a run started with Ctrl+C ignored
           (port/link.py's own, which goes on at it); a second Ctrl+C
           while the exit-time function waits ends it at once; without
           time_limit.c (the control) Ctrl+C ends it at once
  worklist the platform's work list (platform-todo.tsv): the names most
           objects reference first, and none the port's own code calls only
           where there is one (a weak reference)
  symbols  an object's symbols as link.py reads them itself:
           what nm and readelf give, for test objects of both compilers
           with every kind of symbol; what it leaves to those tools; and
           the renamed copies --reuse keeps, made again when their object
           or names change
  reuse    --reuse: a compile command compared with the
           object's path left out and the tag's folder written from the
           folder (command_key), so an object copied from another tag's
           folder counts and a changed flag does not; the newest time of a
           source and the files it includes by name (source_state: a .cpp
           and a .inl followed, a header not), and a source a header
           includes by name counted with the headers (headers_state);
           a Windows object's record
           (reusable) kept for the same command and text and refused when
           the object is older than its inputs, its text changed or the
           record is gone; and the Windows run's wait (windows_wait) at
           Ctrl+C: the program's own status, never stopped from here
  sources  what a relink reads of the source text: the source
           index made from the record an earlier link left is the one made
           from the text, name for name and in the same order, for a
           made-up tree; a changed, a new and a deleted file, a record
           another link.py wrote and one that cannot be read; the headers
           each file includes; the order and the threads kept_or_built
           uses; and COFF objects' names read many at a time
  source   --source PORTFILE=FILE: on a made-up tree the pairs
           link.py takes (a port file of the Linux link and an existing
           file with the same ending) and each one it refuses with its
           reason (a test, a file a folder deeper, a file that is not
           there, a pair given twice, another ending); and on this tree
           one port file built by build_port_sources from a scratch form:
           the object has the form's code under the port file's object
           name, the form finds a header of the port file's folder, and
           the result names the form; a form that does not compile is a
           failed file with the form's place.
  leftout  the port files a link leaves out: on a made-up
           tree, a test and a file a folder deeper are left out by rule
           and a file in a folder of port/ is not (port_files_by_rule);
           a file that does not compile is named with the place and text of
           the compiler's first error, fails its link unless
           --allow-left-out, and comes first in port-left-out.tsv. And a
           Ctrl+C that comes as a run ends by itself (InterruptNotes,
           run_image): a run that ends with status 7 at the very interrupt
           link.py gets keeps that status in every try (never 0), with the
           interrupt left in the caller's notes or, with none, passed on
           once the run's end is collected
  standin  --stand-in: a made-up stand-ins file of port/link/stand_ins.cpp's
           form (the tree's offers none) compiled as link.py compiles that file, with and
           without its stand-in asked, and linked with a game file that
           declares the global and port/link/start.cpp: asked, the global
           points at a zero-filled record when the game's main runs and
           the run's line is one link.py reads; not asked, the object
           defines nothing and the global stays null; the names are read
           from the file; the tree's file offers no stand-in whose global
           the game source fills itself; a name the file does not offer
           and the game fills in no build is refused before anything is
           built, and the retired g_484b38 is not (the tree's game source
           fills it)
  standown a stand-in whose global the game source fills itself
           (stand_in_own_answers): in a made-up root, a start-up
           registration's record that takes the global's address is found
           with its file and line (src/*.cpp, include/*.h), and comments,
           strings, a logical and, a field's or an element's address and a
           longer name are not; '#if GAME_BUILD', '#if !GAME_BUILD', their
           '#else', '#if 0' and the link's own files are followed; the
           words name the place; stand_in_choice leaves out a
           name the game source fills in this link, keeps one the file
           offers, leaves out a retired one (not offered) the game fills
           only in the other build or another file, with its own words,
           and refuses any other; stand_in_elsewhere finds the place in
           either build; and the tree's own answer is said
  portopt  --port-opt: the port's C command with its optimisation level
           replaced (one -O flag, the rest kept in order), and the software
           pixel stage's file compiles with its folder's command at -O3;
           --port-flag: its flag once in a port C file's command
  nopic    the port's Linux C commands get -fno-pic at their end unless
           they name a kind of code of their own, and --port-flag's come
           after it; an object built so reads another file's variable at
           its address and not through a table
  early    a start with nothing changed since the tag's last link: when
           the image counts as current, its start before link.py's own
           steps, and its end by the time limit, by Ctrl+C, by itself
           and when link.py stops
  splitdebug the run image's file: its debug information goes to
           a file beside it that it names; it loads the same bytes, keeps
           its symbols and its build ID and runs the same; an image without
           any, one objcopy cannot split and one with no objcopy installed
           stay as they were linked; the program asks for no executable
           stack
  ownlibs  the host's C++ and compiler support libraries: a
           program that names something in each, linked with link.py's words
           for them, asks the system for neither and runs, by the driver
           this compiler's links use; the same with no static C++ library
           on the host for a program that names nothing in it
  chains   the samples' call chains: of a
           program with 6 waiting threads and a busy one 300 calls deep,
           none is worked out while the run stands still, the deep one goes
           on past the bytes searched for its start, a waiting thread's is
           worked out once, and --sample-chains leaves out the others'
  hostfp   --host-fp: the port's Linux C commands get
           -msse2 -mfpmath=sse at their end unless they name an -mfpmath of
           their own (port/graphics') or turn SSE off, and with 'folder'
           stay as their folder gives them; build_port_sources builds a
           port C file with the flags by default and without them under
           'folder'; and a double's arithmetic in a port folder's command
           compiles to SSE2 instructions with the flags and to x87's
           without. The Windows build's three port C commands
           (windows_port_c_commands) get the flags the same way,
           and the runtime's Windows command compiles the double's multiply
           to mulsd by default and, under 'folder', to what its owner's
           command gives
  progress what a run reached (--run's progress.tsv): a program that
           counts frames and draw calls in the graphics device's own state
           record, built with port/graphics's C command, is read while it
           runs; and the summary's mixer line (the first move after the
           mixer's first value, or none)
  pad      the scripted gamepad (--press, port/link/pad.c) linked with a
           stand-in for the runtime's gamepad calls: it plugs one gamepad
           in, presses each button of its script at its time for its hold,
           in the order of the times, and leaves out an entry it cannot read
  cleanup  what a run leaves (--keep-run-files keeps it): the drive
           folders the run made are deleted, a folder that was there before
           and one a HALO2_PORT_DRIVE_<LETTER> folder stands in for are
           not, and so is the frame file; frame_numbers reads a made-up
           frame's size, pixels not black and distinct colours
  windows  the Windows mode's own parts (--windows; no Windows program is
           run): a COFF name as the ELF objects spell it, the linker's map
           read back, what a tree without the recipe's pieces is told; the
           Windows run's stand-ins compiled for a COFF target define each
           missing name exactly and import only the write and the exit
           they use; port/link/start.cpp defines main in an ELF object and
           _main in a COFF one (skipped without clang's Windows target); the
           crash report's callers: each form of a call a return
           address follows (follows_call) and not a jump, a push or other
           bytes, and a made-up image's bytes read by relative address
           (pe_reader)
  winwork  the Windows run's own parts (no Windows program is
           run): the settings that become Z: paths (HALO2_PORT_XBE among
           them), the "ended" row's kinds, and with clang's Windows target
           the game's sound work call counted in a COFF link: a game object
           that calls it copied with the call pointed at the counting entry,
           the entry, and a linked image whose map has both; the devices'
           progress fields as the Windows build lays them out
           (windows_progress_fields, from a made-up map; a field the map
           lacks the object of named as not read); a host process
           that stands in for the run's Wine process (a made-up image file
           mapped from its first byte, the run's own setting in its
           environment) found by windows_image_process, and its counter read
           by WindowsProgressReader while it counts three times; an orphan
           that comes to link.py while it is the orphans' parent
  windrives the Windows run's console drives
           (no Windows program is run): windows_run with a stand-in for the
           Wine command, which writes to the drives and says what it found
           there. With no --port-root they are a fresh folder of the run's
           own, gone after it with the frame file and its counts; with
           --port-root and --keep-run-files a second run finds what the
           first left, the program given that folder as a Z: path; without
           --keep-run-files a drive that was there before the run stays,
           with what the run wrote in it, and one the run made is deleted;
           a loose file in the folder is no drive and stays; run.txt's
           drives and deleted rows say so in the Linux run's words; a
           folder named in Cyrillic reaches the program by its name, in a
           UTF-8 locale; and
           link.py refuses a --port-root that names a file, or nothing,
           before it makes its folder
  winsample the Windows run's samples and its run.log
           (no Windows program is run): windows/run.log's text
           (windows_run_log) keeps each stream's last characters under the
           plain headings a harness reads the run folder's whole streams
           by, a desktop start's Wine stream after them, and writes no
           stream a second time beside it; the words for the streams it
           cuts (windows_log_cut: each with its length and its
           whole file, none for streams that fit); the names --watch reads from a made-up
           lld-link map (windows_globals: data names, not code names) and
           a function found by address (WindowsCode); a host process that
           stands in for the run's Wine process (its image file mapped
           where the host puts it, not at the map's base) sampled by
           WindowsSampler through WindowsProgressReader while it runs: a
           global that counts three times, a field through a pointer the
           process holds, the game time through its pointer, a name the
           map lacks listed as not read; and samples.tsv, watch.tsv and
           run.txt's samples rows from write_samples; and the threads'
           places on request: a
           stand-in for the start-up answers the request file with made-up
           lists over a made-up image file's code, one request left
           unanswered, and the samples' thread rows, call chains (a frame
           between two links among them), run.txt rows and words are
           checked, with a start-up that answers nothing asked three times
           and no more, one whose answer comes late asked on with a longer
           wait, and windows_request_lists cutting the lists from
           the stream
  winplaces the threads' places the Windows start-up writes at its time
           limit, from made-up lines
           and a made-up map with the image moved: a row a thread (main
           marked; where; the image's return addresses on its stack, the
           words that follow no call left out), a count row, places not
           done, and the main thread's own line when it is the only one;
           the lines match port/runtime/test.py's WINDOWS_THREAD_LINE once
           that is in the tree; a crash's list: the thread
           that crashed marked, on the main thread and on another, and the
           lists written on request before it left out of the count
  threadstack the threads' alternate signal stack
           (port/link/thread_start.c): a thread host code starts with a
           256 KB stack uses it up, in a link as port/link.py makes it
           (the runtime's line and the run image's report), in one without
           the file and with the runtime's setting at 0 (the signal alone);
           and a thread a library loaded at run time starts inside itself,
           which comes to the image's own thread start; one
           such thread started with every signal blocked (the host Vulkan
           device starts its own with three of the four fault signals
           blocked; its beginning lets them in); and the
           threads' census at the time limit:
           the main thread, one of the port's code, one of a library's
           and the C library's own timer helper, each by its row
  bridge   a Linux-named link (GCC, clang's linux target) only: a game
           file calls a standard call, a fast call and a C++ standard call
           by their Linux names, and port code defines them under their
           Microsoft names only (_name@8, @name@12, ?name@@YG...);
           port/link.py's linux_names() checks each declaration, writes the
           jumps, and the linked program's results and stack pointer come
           out as the calls' own; a fourth name the game declares with 4
           bytes of arguments while the port defines @8 is not bridged;
           and the other way round, names only the port's code uses by
           their Microsoft form: operator delete's (to the game's), the
           array form's, which a second port file defines itself (that
           definition steps aside), and a global of the game
           file's the port file fills (given the game's name;
           one named as a float where the game's is a double is not)
  members  a Linux-named link only: a game file calls an object whose
           table of virtual functions it builds by hand from standard
           calls, and a C++ replacement (as port/link/member_tables.cpp)
           takes the object's place (port_replacements, the game's own
           definition made weak in the link copy); and it uses a class
           whose constructor, member, static datum and table of virtual
           functions the port's C code defines under Microsoft names with
           __thiscall, built with the host's member call (linux_names
           bridges the members and the table, and renames the datum). Each
           result and the stack pointer come out as the calls' own; linked
           without the replacement, the hand-built object's calls do not
  replaced a Microsoft-named link only: a port file takes the place of a
           game's function that has a decorated name (the mark
           port_link_replaces_<name>): the program calls the port's in
           either order of the objects, whichever tool copies them, and the
           log's count says so; without the mark the first one is taken
  runtime  the game's C runtime calls: a game file calls each name
           port/link/game_runtime.c defines as the game does (memcpy as
           an aggregate's copy, atexit as a static object's destructor
           registration), linked through port/link.py's plan
           (game_runtime_plan), which points its calls at the file's
           port_game_ definitions: each call gives the meaning the game
           relies on, with the stack pointer the same after it, and the
           game object's copy names none of them plainly. The 18 no run
           reaches (the file, print and scan calls, asin, atoi, calloc,
           free, strchr, strcpy, strncmp) are called with edge cases too
           and each result compared with the host library's own function
           called from host code (RUNTIME_HOST); the files are written and
           read in the check's folder. A Linux-named build (GCC, clang's
           linux target) also tests the 11 names of the file's part for
           such a build's game objects (floorf, operator new, new[],
           delete and delete[], __cxa_atexit, the two guard calls,
           __cxa_pure_virtual, __divdi3 and __udivdi3), each against the
           host's own: new of more than the address space is null, as the
           host's nothrow form gives, and a pure virtual slot ends a child
           process as the host's own does. Then with --count-calls' entries
           in front, the run's reader counts each name as often as the
           program called it
  loops    port/link/loops.py and --game-opt's flags, on a game file with
           two waits for another thread (one with a call on one path, as the
           game's, one with none), an endless loop written on purpose, a list
           walk and a counted loop: unoptimised, the two waits and the
           endless loop are listed and nothing else; at -O2 alone the first
           wait is endless and the endless loop is gone, and compare_loops
           says both; with --game-opt 2's flags the first wait and the
           endless loop are as written (the wait with no call at all no flag
           keeps: it shows as endless, which is what the list is for; none of
           the GCC flags tried keeps the first wait either, and its list is
           held to say so)
  reach    port/link/reach.py on two files: five variables (three locals,
           two globals) shorter than what the other file's functions write
           through their address, one only through a call inside the other
           file and one only in a loop, are listed with their sizes; their
           matching variables of the right size, and a local reached at an offset
           known only when the program runs, are not (clang only); and
           after_global tells a neighbour the game had from another
  gamereach port/link/reach.py over every game file (src/*.cpp), built with
           port/link.py's game command for the port's compiler (a clang
           msvc target; --reach's list, without the port's own files; other
           compilers and targets skip it): every variable
           it lists must be in port/link/reach_known.tsv, reached no farther
           than the list says, so a new short variable, or a new access past
           a listed one, fails the check; a listed variable no longer found
           (the game's source corrected it) or found with another size is
           said, and its row is then to be deleted. From the same compiles
            the functions and globals the files disagree about,
           each of which must be in port/link/names_known.tsv.
           --no-game-reach leaves it
           out (it takes about a minute); the list is written to
           build/port/link-test/game-reach/reach.tsv
  names    one name, two meanings, on two game files made here
           and a C file: the inline functions the two do not agree on are
           listed (another constant, another text, another function of the
           file's own behind the same call, the file's own variable, another
           order of a class table's slots, a strong definition beside an
           inline one), with the one the linker keeps, which the linked
           program answers with; the ones that agree are not (the same call to
           a function that lies elsewhere in its file, a switch's table, a C
           file's text or constant elsewhere in its pool, a weak fallback of
           a port file). The functions a caller is answered
           by or passes to another way than the definition says are listed (a
           result of another size, in registers where the definition writes it
           through a pointer, a structure by value of another size) and a
           global declared larger than it is defined; a result the caller
           leaves, an incomplete type behind a class table and a global
           declared smaller are not. The known list's words: new, more forms
           than listed, gone, and gone not said of a part of the files. The
           port's compiler only (GCC and clang's Linux target: that the lists
           say why they are empty)
  refused  a file the compiler refuses, at a relink with --reuse:
           not tried again while its source, headers and command are the same,
           its errors the first try's, and tried again once one of them
           changes; a failure that is not the source's (a missing header, a
           compiler that was killed or found no room) is always tried again.
           The debug information's types GCC's link reads: the same from the
           record as from the compiler
  data     the folder of the game's data (port/link/data_folder.c):
           a program of that file and a stand-in for the runtime's mapping,
           started with whole folders made up here (map files of a header
           and a few bytes, fonts of a version word), then with one thing
           wrong at a time: each
           gets its line, a whole one none, main runs either way and not at
           all with HALO2_PORT_DATA_CHECK, a folder that is not there is not
           made, and port/link.py's report has the words; what the file says
           of the game (the build, the sizes) is what the game's source says;
           the lines are printed while the run goes, a Linux run's and a
           Windows run's; beside the runtime's calls for the
           player (port/runtime/host_player.h) the first line goes to the
           one with the message window and the others to the log
  windata the same lines from a Windows program under Wine, with
           no display, and the start file demo.py writes for a Windows PC
           with that program in the game's place (left out where there is no
           Wine; the port's compiler alone, as winnames)
  winnames the Windows image of the port's own files alone, for
           each C library DLL, by the link's own steps: it lacks no name but
           the game's own, and a compiler's call of cbrt put into one file
           is named, for msvcrt.dll alone; the log of a link that keeps the
           objects still has the command that built each
  player port/window/demo.py's one command and its folder for a
           Windows PC ask the link for the optimised build, for the plain
           one with --unoptimised, and an option given after -- counts;
           demo.py, the start file it writes, link.py and the program have
           the same words for a line on the game's data; the start file
           says what is wrong before it starts the game, and demo.py refuses
           a folder no run could start with, each with its reason
  output   run.log keeps the last part of a long standard output; the
           whole of it goes to run-stdout.txt byte for byte, and a later
           run whose output fits deletes that file; a folder named in
           Cyrillic is written in UTF-8, the run's own bytes as they were,
           and no character of several bytes is cut in two
  tools    the tools a link needs: on this host --check-tools
           finds every one the link's options need (exit 0); with a PATH
           that lacks the game files' compiler (or, for the port's compiler,
           llvm-undname, without which the keep units were left out
           silently), port/link.py stops within
           seconds, before it makes its folder, with a few plain lines
           naming that tool and its package and no traceback (exit 1), and
           --check-tools names it MISSING (exit 1)
  samplemod --sample-module: the file's loading and what is
           refused before a build (no file, a file that does not load, one
           with no sample function; port/link.py itself stopped by an
           empty value, as it is for --sample-command since this round);
           the test program's 'deep' run sampled
           with a file whose begin, sample and end write down their view:
           begin first, a call a sample with the watched values, the label's
           value, the game time, the script thread and the main thread's
           call chain, end last; the same run with Sampler.take and
           StreamLines.__init__ wrapped the way a caller that loads link.py
           as a module wraps them (port/play's driver), which sees the same
           values; a host program that writes a numbered line to each
           stream every 50 ms: every line given once, in order, some of
           them while the run goes; a sample function that raises: each
           call counted, the first few written whole to the log, the run's
           words saying how many
  watchadd the watches added while a run goes:
           --watch-file's reader (comments, a last line
           half written, a line taken out); the test program's 'deep' run
           sampled while a --sample-module file adds watches (view.watch)
           and the file of --watch-file grows, a line of it in two parts:
           each one read from the right sample on, by labels given before
           it, those that cannot be read named with why at once, watch.tsv
           with a column for each and run.txt's words saying from when;
           the same on the Windows run's sampler, whose image has moved by
           then (a stand-in for its process; no Windows program is run);
           and port/link.py itself stopped by the option without --sample,
           by a file that is not there and by a line that cannot be read
  inside   the globals whose address lies inside another file's record
           (port/link/inside.py): a small program of three files linked
           with the names apart, when it reads zeros through such names, and with the
           names joined, when it reads what the record's file wrote: C++ and C
           names, start values on either side, a table inside a record with a
           name inside it, a name no file defines; an array declared too long,
           an object another one overlaps and a constant left apart; a name
           gone from the files; what cannot be joined said and failing; the
           known list's words; a name a port file defines weakly, for the
           links of its own tests; and, with the port's
           compiler, the same places, start values and weak name in a
           Windows image (made, not run)
  past     the places outside their variable (port/link/past.py): two files
           with four such places, one before its variable and one in a start
           value, are listed with those four and no other; the same files with
           every place inside give none; of an optimised file (the port's C
           files) the start values alone count; an object that cannot be read
           is said

Run from the repository root, with Python 3, the compilers and no Wine:

  python3 port/link/link_test.py                     # clang, msvc-elf (the port's compiler)
  python3 port/link/link_test.py --compiler gcc      # GCC, the probe's command and the
                                                     # flags a GCC link adds for its objects
  python3 port/link/link_test.py --no-game-reach     # the machinery alone, without the game's files

Files go to build/port/link-test/. Exit status 0 when every check passes.
"""

import argparse
import collections
import concurrent.futures
import importlib.util
import json
import os
import re
import shutil
import signal
import struct
import subprocess
import sys
import threading
import time
from pathlib import Path

# port/link.py and the modules it loads leave no compiled copy in a cache
# folder beside them
sys.dont_write_bytecode = True

ROOT = Path(__file__).resolve().parent.parent.parent
sys.path.append(str(ROOT / "port"))
import test_settings  # noqa: E402  (port/test_settings.py)

# The test file. Each call is between two reads of the stack pointer. It
# is built as the game is, without optimisation: then the code restores the
# stack pointer after every statement (an optimised build may fold one
# call's argument space into the next, so two reads can differ), and a
# stand-in that pops too much or too little shows as a difference. The calls cover a C call, a
# standard call, a fast call with stack arguments, a fast call with a
# float argument (which travels on the stack), a member function, a
# standard-call member function, and a float result.
TEST_SOURCE = r"""
// generated by port/link/link_test.py
struct port_test_class
{
	long member(long a, long b, long c);
	long __stdcall std_member(long a, long b);
	long __fastcall fast_member(long a, long b);
};
extern "C" long __cdecl port_test_c(long a);
extern "C" long __stdcall port_test_std(long a, long b, long c);
extern "C" long __fastcall port_test_fast(long a, long b, long c, long d);
long __stdcall port_test_cpp_std(long a, float b, double c);
long __fastcall port_test_cpp_fast(long a, float b, long c, long d);
float port_test_cpp_float(long a, long b, long c);
long __fastcall port_test_wide(__int64 a, long b, long c);
long __stdcall port_test_small(bool a, short b, char c);
extern "C" long __stdcall port_test_make(long a, port_test_class **out, long c);
long __fastcall port_test_cpp_make(long a, long b, void **out);
long __fastcall port_test_reg_make(void **out, long b);
extern long port_test_global;
extern long port_test_array[];

struct port_test_left { long same(); };
struct port_test_right { long same(); };
long port_test_left::same() { return 2; }      /* the other in SECOND_SOURCE */

/* the port runtime's refusal (port/compat/msvc_runtime.c's operator delete
   of an address its new did not return), as it says it and stops */
extern "C" int __cdecl snprintf(char *buffer, unsigned long size, const char *format, ...);
extern "C" int __cdecl write(int fd, const void *data, unsigned long size);
extern "C" void __cdecl abort(void);
extern "C" int __cdecl usleep(unsigned long microseconds);

#define PORT_TEST_SP(v) __asm__ __volatile__("movl %%esp, %0" : "=r"(v))
static volatile long port_test_spin_count;
static long *volatile port_test_null;      /* a pointer the program holds as zero */
static char port_test_bytes[64] __attribute__((aligned(16)));
/* globals of two alignments, after a byte: each keeps its object's in the image */
char port_test_byte = 1;
long port_test_aligned[4] __attribute__((aligned(16))) = {1, 2, 3, 4};
long port_test_plain[3] = {5, 6, 7};

static void __attribute__((noinline)) port_test_refuse(void *block)
{
	char message[192];
	int n = snprintf(message, sizeof(message), "port runtime: operator delete of 0x%08lX, called from 0x%08lX: "
	                 "operator new did not return this address. Stopping.\n",
	                 (unsigned long)block, (unsigned long)__builtin_return_address(0));
	write(2, message, (unsigned long)n);
	usleep(600000);                     /* the run's memory map is read meanwhile */
	abort();
}

extern "C" int __cdecl port_test_main(int argc, char **argv) __asm__("main");

/* the game's script runtime as its headers lay it out (include/hs_scheduler.h,
   include/data_array.h, include/globals.h, include/hs.h), which port/link.py's
   --sample reads: a record pool's size at 0x24, its high-water index at 0x38
   and its records at 0x44; a thread's salt, kind, script, sleep and top
   frame (0x10), its bottom frame at 0x18; a frame's next and node; a node's
   function index (+2), flags (+6), next (+8) and value (+0x10, a call's
   name node, whose next is the first argument); the game time at +8 */
struct port_test_pool
{
	char name[0x20];
	long maximum_count;
	long size;
	char unknown28[0x10];
	long high_water;
	char unknown3c[8];
	unsigned char *data;
	long bitmap;
};
struct port_test_time { char unknown00[8]; long game_time; };
struct port_test_function { short return_type; unsigned short flags; void (*evaluate)(void); };
static void __attribute__((noinline)) port_test_evaluate(void) { port_test_spin_count++; }
static port_test_function port_test_function_3 = {0, 0, port_test_evaluate};
port_test_function *g_hs_functions_table[4] = {0, 0, 0, &port_test_function_3};
static unsigned char port_test_threads[2 * 0x418];
static unsigned char port_test_nodes[22 * 0x14];
static port_test_pool port_test_thread_pool, port_test_node_pool;
static port_test_time port_test_clock;
port_test_pool *g_hs_threads = &port_test_thread_pool;
port_test_pool *g_hs_expression_nodes = &port_test_node_pool;
port_test_time *g_game_time_globals = &port_test_clock;
/* the scenario's script block (include/hs_scheduler.h, s_hs_scenario and
   s_hs_script): its count at 0x1b8 and records at 0x1bc; a record's type,
   return type and root node at 0x20 (--script-body) */
static unsigned char port_test_scenario[0x240];
static unsigned char port_test_script_block[3 * 0x28];
void *g_scenario = port_test_scenario;

/* --watch's indexes and number kinds: four records of three floats, a
   pointer to them, an index with a salt in its high half, the game's none
   as an index, and a double */
float port_test_places[12] = {1.5f, 2.5f, 3.5f, -4.25f, 5.0f, 6.75f, 0.125f, 8.0f, 9.5f, 10.0f, 11.0f, 12.0f};
float *port_test_places_at = port_test_places;
long port_test_place_index = 0x56780001;
long port_test_none_index = -1;
double port_test_double = 2.25;

/* one script thread (the second record): script 5, sleeping until tick 100
   at game time 40, its one frame evaluating node 2, a call of function 3
   whose one argument is a call of function 3, six calls deep, the last
   with the value 7 (each call's name node is the node before it, whose
   next is the argument) */
static void port_test_node(int index, short function_index, unsigned char flags, long next, long value)
{
	unsigned char *n = port_test_nodes + index * 0x14;
	*(short *)n = (short)(0x70 + index);
	*(short *)(n + 2) = function_index;
	n[6] = flags;
	*(long *)(n + 8) = next;
	*(long *)(n + 0x10) = value;
}
static void port_test_scripts(void)
{
	port_test_thread_pool.size = 0x418;
	port_test_thread_pool.high_water = 2;
	port_test_thread_pool.data = port_test_threads;
	port_test_node_pool.size = 0x14;
	port_test_node_pool.high_water = 22;
	port_test_node_pool.data = port_test_nodes;
	port_test_clock.game_time = 40;
	unsigned char *t = port_test_threads + 0x418;
	*(short *)t = 0x1234;
	*(long *)(t + 4) = 5;
	*(long *)(t + 8) = 100;
	*(unsigned char **)(t + 0x10) = t + 0x18;
	*(long *)(t + 0x1c) = 2;
	for (int level = 0; level < 6; level++)
	{
		port_test_node(2 + 2 * level, 3, 0, -1, 1 + 2 * level);           /* a call; its name node */
		port_test_node(1 + 2 * level, 3, 1, level < 5 ? 4 + 2 * level : 13, 0); /* the name; the argument */
	}
	port_test_node(13, 0, 1, -1, 7);     /* a value, the last argument */
	/* three scripts: 0, the thread's call chain from node 2; 1, a call of
	   function 3 (name node 15) with a real 0.5 (type 6), a boolean true
	   (5), a short -2 (7), a global 0x8003 and a call of script 0 (name
	   node 21); 2, no root node */
	port_test_node(14, 3, 0, -1, 15);
	port_test_node(15, 3, 1, 16, 0);
	port_test_node(16, 6, 1, 17, 0x3f000000);
	port_test_node(17, 5, 1, 18, 1);
	port_test_node(18, 7, 1, 19, 0xfffe);
	port_test_node(19, 0, 5, 20, 0x8003);
	port_test_node(20, 0, 2, -1, 21);
	port_test_node(21, 0, 1, -1, 0);
	*(long *)(port_test_scenario + 0x1b8) = 3;
	*(unsigned char **)(port_test_scenario + 0x1bc) = port_test_script_block;
	static const long roots[3] = {0x00720002, 0x007e000e, -1};
	for (int i = 0; i < 3; i++)
	{
		unsigned char *script = port_test_script_block + i * 0x28;
		*(short *)(script + 0x20) = (short)i;
		*(short *)(script + 0x22) = 4;
		*(long *)(script + 0x24) = roots[i];
	}
	/* script 1's name (s_hs_script::name); the others' are empty */
	static const char name[] = "port_test_one";
	for (int i = 0; i < (int)sizeof(name); i++)
		port_test_script_block[0x28 + i] = (unsigned char)name[i];
}

/* three frames deep, still running at the time limit (--sample) */
static void __attribute__((noinline)) port_test_deep_b(int n)
{
	for (;;)
		port_test_spin_count += n;
}
static int __attribute__((noinline)) port_test_deep_a(int n)
{
	port_test_deep_b(n + 1);
	return n;
}

/* a null write under a function whose frame is larger than the fault
   report's stack words reach: its callers come from the frame pointer chain */
static int __attribute__((noinline)) port_test_chain_inner(int n)
{
	port_test_null[5] = n;
	return n;
}
static int __attribute__((noinline)) port_test_chain_outer(int n)
{
	volatile char block[0x800];     /* under a page: no stack probe is called */
	block[0] = (char)n;
	block[sizeof(block) - 1] = (char)n;
	return port_test_chain_inner(n) + block[0];
}

/* a stack overflow: the main thread's stack limited to 1 MB,
   an alternate signal stack of its own as the port runtime gives each of
   its threads one (none with "plain"), then a function with 1,000-byte
   frames that calls itself until the stack is used up */
struct port_test_alt_stack
{
	void *base;
	int flags;
	unsigned long size;
};
struct port_test_limit
{
	unsigned long now, most;
};
extern "C" int __cdecl sigaltstack(const port_test_alt_stack *stack, port_test_alt_stack *old);
extern "C" int __cdecl getrlimit(int resource, port_test_limit *limit);
extern "C" int __cdecl setrlimit(int resource, const port_test_limit *limit);
static char port_test_alt[0x10000];
volatile char *port_test_frame_seen;
static int __attribute__((noinline)) port_test_overflow(int n)
{
	volatile char frame[1000];
	frame[0] = (char)n;
	port_test_frame_seen = frame;
	return port_test_overflow(n + 1) + frame[0];
}
static int __attribute__((noinline)) port_test_overflow_start(int plain)
{
	port_test_limit limit;
	if (getrlimit(3, &limit) == 0 && limit.now > 0x100000)
	{
		limit.now = 0x100000;
		setrlimit(3, &limit);
	}
	if (!plain)
	{
		port_test_alt_stack alt = { port_test_alt, 0, sizeof(port_test_alt) };
		sigaltstack(&alt, 0);
	}
	return port_test_overflow(1);
}

static int __attribute__((noinline)) port_test_calls(int fault)
{
	int bad = 0;
	long before, after;
	port_test_class object;
	if (fault == 2)
		for (;;)
			port_test_spin_count++;     /* still going at the time limit */
	if (fault == 4)
		for (;;)
			__asm__ __volatile__("int $0x80" : : "a"(29));   /* waits in a system call (pause) */
	if (fault == 8)
		return port_test_deep_a(fault);
	if (fault == 9)
		return port_test_chain_outer(fault);
	if (fault == 3)
	{
		port_test_null[5] = 7;          /* a write 0x14 bytes past a null pointer */
		return 0;
	}
	if (fault == 5)
		__asm__ __volatile__("ud2");    /* the compiler's trap for unreachable code */
	if (fault == 7)
	{
		port_test_refuse(port_test_bytes + 16);    /* a release the runtime refuses */
		return 0;
	}
	if (fault == 6)
	{
		/* an aligned SSE store 4 bytes past a 16-byte boundary */
		__asm__ __volatile__("xorps %%xmm0, %%xmm0\n\tmovaps %%xmm0, (%0)" : : "r"(port_test_bytes + 4) : "memory");
		return 0;
	}
	if (fault)
		return (int)(port_test_global + port_test_array[5]);
	PORT_TEST_SP(before); port_test_c(1); PORT_TEST_SP(after); bad |= (before != after) << 0;
	PORT_TEST_SP(before); port_test_std(1, 2, 3); PORT_TEST_SP(after); bad |= (before != after) << 1;
	PORT_TEST_SP(before); port_test_fast(1, 2, 3, 4); PORT_TEST_SP(after); bad |= (before != after) << 2;
	PORT_TEST_SP(before); port_test_cpp_std(1, 2.0f, 3.0); PORT_TEST_SP(after); bad |= (before != after) << 3;
	PORT_TEST_SP(before); port_test_cpp_fast(1, 2.0f, 3, 4); PORT_TEST_SP(after); bad |= (before != after) << 4;
	PORT_TEST_SP(before); float f = port_test_cpp_float(1, 2, 3); PORT_TEST_SP(after);
	bad |= (before != after || (PORT_TEST_FLOAT_RESULT && f != 0.0f)) << 5;
	PORT_TEST_SP(before); object.member(1, 2, 3); PORT_TEST_SP(after); bad |= (before != after) << 6;
	PORT_TEST_SP(before); object.std_member(1, 2); PORT_TEST_SP(after); bad |= (before != after) << 7;
	PORT_TEST_SP(before); object.fast_member(1, 2); PORT_TEST_SP(after); bad |= (before != after) << 8;
	PORT_TEST_SP(before); port_test_wide(1, 2, 3); PORT_TEST_SP(after); bad |= (before != after) << 9;
	PORT_TEST_SP(before); port_test_small(true, 2, 3); PORT_TEST_SP(after); bad |= (before != after) << 10;
	void *made[4] = {0, 0, 0, 0};
	PORT_TEST_SP(before); port_test_make(1, (port_test_class **)&made[0], 3); PORT_TEST_SP(after);
	bad |= (before != after) << 11;
	PORT_TEST_SP(before); port_test_cpp_make(1, 2, &made[1]); PORT_TEST_SP(after); bad |= (before != after) << 12;
	PORT_TEST_SP(before); port_test_reg_make(&made[2], 2); PORT_TEST_SP(after); bad |= (before != after) << 13;
	port_test_make(1, (port_test_class **)&made[3], 3);
	/* the stand-in objects: each call hands back a fresh zero-filled block */
	if (PORT_TEST_FAKE && (!made[0] || !made[1] || !made[2] || !made[3] || made[0] == made[3] ||
	                       made[0] == made[1] || made[1] == made[2] || *(long *)made[3] != 0))
		bad |= 1 << 14;
	port_test_c(2);
	return bad;
}

extern "C" int __cdecl port_test_main(int argc, char **argv)
{
	port_test_left left;
	port_test_right right;
	if (left.same() != 2 || right.same() != 3)
		return PORT_TEST_SAME_STATUS;    /* the two functions became one */
	if (argc > 1 && argv[1][0] == 'u')
		return port_test_calls(5);      /* "unreachable" */
	if (argc > 1 && argv[1][0] == 'a')
		return port_test_calls(6);      /* "aligned" */
	if (argc > 1 && argv[1][0] == 'r')
		return port_test_calls(7);      /* "refused" */
	if (argc > 1 && argv[1][0] == 'd')
	{
		port_test_scripts();
		return port_test_calls(8);      /* "deep" */
	}
	if (argc > 1 && argv[1][0] == 'c')
		return port_test_calls(9);      /* "chain" */
	if (argc > 1 && argv[1][0] == 'o')
		return port_test_overflow_start(argc > 2);  /* "overflow" [plain] */
	int bad = port_test_calls(argc > 4 ? 4 : argc > 3 ? 3 : argc > 2 ? 2 : argc > 1);
	if (argc > 1)
		return 0;
	for (int i = 0; i < 16; i++)
		if (bad & (1 << i))
			return i + 1;            /* the first call that moved the stack pointer */
	return 0;
}
"""

# the second file: another class's member function of the same name,
# defined in its own object as two game files would
SECOND_SOURCE = r"""
// generated by port/link/link_test.py
struct port_test_right { long same(); };
long port_test_right::same() { return 3; }
"""

# a global whose type the first file that uses it leaves incomplete and a
# second file completes: port/link.py measures it in the second (20 bytes)
SHAPE_FIRST = r"""
// generated by port/link/link_test.py
struct port_test_shape;
extern port_test_shape port_test_shaped;
void *port_test_shape_address() { return &port_test_shaped; }
"""
SHAPE_SECOND = r"""
// generated by port/link/link_test.py
struct port_test_shape { long words[5]; };
extern port_test_shape port_test_shaped;
long port_test_shape_word() { return port_test_shaped.words[4]; }
"""

# the end of a run: the game's main (the name port/link/start.cpp calls)
# registers an exit-time function, as the port's sound device does, and
# exits with a status; a static object's destructor is registered by the
# static constructors before main. With port/link/start.cpp the status
# stays, the later function runs and the destructor does not (the console
# never runs it); with a plain main (the control) the destructor runs.
EXIT_SOURCE = r"""
// generated by port/link/link_test.py
extern "C" int __cdecl write(int fd, const void *data, unsigned long size);
extern "C" int __cdecl atexit(void (__cdecl *function)(void));
extern "C" void __cdecl exit(int status);
struct port_test_static
{
	port_test_static() {}
	~port_test_static() { write(2, "port test: destructor ran\n", 26); }
};
port_test_static port_test_object;
static void __cdecl port_test_later(void)
{
	write(2, "port test: later ran\n", 21);
}
void program_run()
{
	atexit(port_test_later);
	exit(PORT_TEST_EXIT_STATUS);
}
"""
EXIT_PLAIN_MAIN = r"""
// generated by port/link/link_test.py: a main without port/link/start.cpp's end
void program_run();
extern "C" int __cdecl port_test_plain_main(int argc, char **argv) __asm__("main");
extern "C" int __cdecl port_test_plain_main(int argc, char **argv)
{
	(void)argc;
	(void)argv;
	program_run();
	return 0;
}
"""
EXIT_STATUS = 7

# the end of a run at the time limit (port/link/time_limit.c): the game's
# main registers an exit-time function, says it is ready and then spins
# (PORT_TEST_TIME_WAIT unset) or sleeps a second at a time (set), until the
# time limit's signal
TIMEEND_SOURCE = r"""
// generated by port/link/link_test.py
extern "C" int __cdecl write(int fd, const void *data, unsigned long size);
extern "C" int __cdecl atexit(void (__cdecl *function)(void));
extern "C" char *__cdecl getenv(const char *name);
extern "C" unsigned int __cdecl sleep(unsigned int seconds);
struct port_test_static
{
	port_test_static() {}
	~port_test_static() { write(2, "port test: destructor ran\n", 26); }
};
port_test_static port_test_object;
volatile int port_test_spins;
static void __cdecl port_test_later(void)
{
	write(2, "port test: later ran\n", 21);
}
void program_run()
{
	int waits = getenv("PORT_TEST_TIME_WAIT") != 0;
	atexit(port_test_later);
	write(2, "port test: ready\n", 17);
	for (;;)
	{
		if (waits)
			sleep(1);
		else
			port_test_spins++;
	}
}
"""

# the graphics backend's end, for the same run: it says that it ran
TIMEEND_GRAPHICS = r"""
/* generated by port/link/link_test.py */
#include <unistd.h>
void port_vulkan_end(void)
{
	write(2, "port test: graphics ended\n", 26);
}
"""

# check_thread_stack: a game file whose main has host code start
# a thread that uses its stack up, or (PORT_TEST_EXIT_FAULT) registers an
# exit-time function that faults (null: a write through a null pointer;
# deep: a stack overflow on the thread that runs it) and waits for the time
# limit; and the host code, built as a port C file
THREADSTACK_GAME = r"""
// generated by port/link/link_test.py
extern "C" int __cdecl write(int fd, const void *data, unsigned long size);
extern "C" int __cdecl atexit(void (__cdecl *function)(void));
extern "C" char *__cdecl getenv(const char *name);
extern "C" unsigned int __cdecl sleep(unsigned int seconds);
extern "C" void __cdecl port_test_thread_overflow(void);
extern "C" void __cdecl port_test_library_thread(const char *library);
extern "C" void __cdecl port_test_deep_stack(void);
extern "C" void __cdecl port_test_null_write(void);
extern "C" void __cdecl port_test_census(const char *library);
static void __cdecl port_test_exit_fault(void)
{
	const char *how = getenv("PORT_TEST_EXIT_FAULT");
	write(2, "port test: exit-time function ran\n", 34);
	if (how && how[0] == 'd')
		port_test_deep_stack();
	else
		port_test_null_write();
	write(2, "port test: exit-time function came back\n", 40);
}
void program_run()
{
	if (getenv("PORT_TEST_EXIT_FAULT"))
	{
		atexit(port_test_exit_fault);
		write(2, "port test: ready\n", 17);
		for (;;)
			sleep(1);
	}
	if (getenv("PORT_TEST_CENSUS"))
	{
		port_test_census(getenv("PORT_TEST_LIBRARY_THREAD"));
		for (;;)
			sleep(1);
	}
	if (getenv("PORT_TEST_LIBRARY_THREAD"))
		port_test_library_thread(getenv("PORT_TEST_LIBRARY_THREAD"));
	else
		port_test_thread_overflow();
	write(2, "port test: thread came back\n", 28);
}
"""
THREADSTACK_HOST = r"""
/* generated by port/link/link_test.py: host code that starts a thread of
   its own and uses that thread's stack up */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <pthread.h>
#include <signal.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
static int port_test_deep(int n)
{
	volatile char frame[1024];
	memset((char *)frame, n, sizeof(frame));
	if (n > 1000000)
		return 0;
	return port_test_deep(n + 1) + frame[n & 1023];
}
void port_test_deep_stack(void)
{
	port_test_deep(1);
}
void port_test_null_write(void)
{
	volatile int *volatile nowhere = 0;
	*nowhere = 1;
}
static void *port_test_thread(void *unused)
{
	(void)unused;
	write(2, "port test: thread ready\n", 24);
	usleep(500000);
	port_test_deep(1);
	return 0;
}
void port_test_thread_overflow(void)
{
	pthread_t thread;
	pthread_attr_t attributes;
	pthread_attr_init(&attributes);
	pthread_attr_setstacksize(&attributes, 256 * 1024);
	if (pthread_create(&thread, &attributes, port_test_thread, 0) == 0)
		pthread_join(thread, 0);
}
/* a host library loaded at run time, as the port loads the graphics
   driver's and the sound server's: its own function starts its thread */
void port_test_library_thread(const char *library)
{
	void *handle = dlopen(library, RTLD_NOW | RTLD_LOCAL);
	void (*start)(void) = handle ? (void (*)(void))dlsym(handle, "port_test_library_start") : 0;
	if (start)
		start();
	else
		write(2, "port test: no library\n", 22);
}
/* the census: a thread of the port's code that waits, a
   library's that waits (started with every signal blocked), and the C
   library's own timer helper, started inside it by its first timer that
   runs its function on a thread */
static void *port_test_idle(void *unused)
{
	(void)unused;
	for (;;)
		pause();
	return 0;
}
static void port_test_tick(union sigval value)
{
	(void)value;
}
void port_test_census(const char *library)
{
	pthread_t thread;
	struct sigevent event;
	timer_t timer;
	void *handle = library ? dlopen(library, RTLD_NOW | RTLD_LOCAL) : 0;
	void (*idle)(void) = handle ? (void (*)(void))dlsym(handle, "port_test_library_idle") : 0;
	pthread_create(&thread, 0, port_test_idle, 0);
	if (idle)
		idle();
	memset(&event, 0, sizeof(event));
	event.sigev_notify = SIGEV_THREAD;
	event.sigev_notify_function = port_test_tick;
	if (timer_create(CLOCK_MONOTONIC, &event, &timer) == 0)
		write(2, "port test: census ready\n", 24);
}
"""
# a stand-in for a host library: it starts a thread inside
# itself, with a 256 KB stack, and uses that stack up;
# also with every signal blocked at its start, and a thread that waits
# (the census)
THREADSTACK_LIBRARY = r"""
/* generated by port/link/link_test.py: a stand-in for a host library */
#define _GNU_SOURCE
#include <pthread.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
static int port_test_library_deep(int n)
{
	volatile char frame[1024];
	memset((char *)frame, n, sizeof(frame));
	if (n > 1000000)
		return 0;
	return port_test_library_deep(n + 1) + frame[n & 1023];
}
static void *port_test_library_main(void *unused)
{
	(void)unused;
	write(2, "port test: library thread ready\n", 32);
	usleep(500000);
	port_test_library_deep(1);
	return 0;
}
/* with PORT_TEST_LIBRARY_BLOCKED set, the thread starts with every signal
   blocked (the host Vulkan device starts its own with three of the four
   fault signals blocked) */
static void port_test_library_block(sigset_t *before)
{
	sigset_t all;
	sigfillset(&all);
	pthread_sigmask(SIG_SETMASK, &all, before);
}
void port_test_library_start(void)
{
	pthread_t thread;
	pthread_attr_t attributes;
	sigset_t before;
	int blocked = getenv("PORT_TEST_LIBRARY_BLOCKED") != 0;
	pthread_attr_init(&attributes);
	pthread_attr_setstacksize(&attributes, 256 * 1024);
	if (blocked)
		port_test_library_block(&before);
	if (pthread_create(&thread, &attributes, port_test_library_main, 0) == 0)
	{
		if (blocked)
			pthread_sigmask(SIG_SETMASK, &before, 0);
		pthread_join(thread, 0);
	}
}
static void *port_test_library_wait(void *unused)
{
	(void)unused;
	for (;;)
		pause();
	return 0;
}
/* the census: a library's thread that waits, started with every signal blocked */
void port_test_library_idle(void)
{
	pthread_t thread;
	sigset_t before;
	port_test_library_block(&before);
	pthread_create(&thread, 0, port_test_library_wait, 0);
	pthread_sigmask(SIG_SETMASK, &before, 0);
}
"""

# the bridge (Linux names): a game file that calls three functions by their
# Linux names and keeps a fourth's address without calling it, and port
# code that defines them under Microsoft names only, as the runtimes do
BRIDGE_GAME = r"""
// generated by port/link/link_test.py
extern "C" int __cdecl write(int fd, const void *data, unsigned long size);
extern "C" unsigned long __stdcall port_test_bridge_s(unsigned long a, unsigned long b);
extern "C" unsigned long __fastcall port_test_bridge_f(unsigned long a, unsigned long b, unsigned long c);
extern "C" unsigned long __stdcall port_test_bridge_bad(unsigned long a);
unsigned long __stdcall port_test_bridge_cpp(unsigned long a, char const *b);
extern "C" unsigned long __cdecl port_test_bridge_release(void *block);
extern "C" unsigned long __cdecl port_test_bridge_release_array(void *block);
extern "C" unsigned long __cdecl port_test_bridge_own_release_array(void *block);
extern "C" unsigned long __cdecl port_test_bridge_fill(int both);
long port_test_bridge_level = 3;
double port_test_bridge_wide = 1.5;
#define PORT_TEST_SP(v) __asm__ __volatile__("movl %%esp, %0" : "=r"(v))
unsigned long (__stdcall *volatile port_test_bridge_kept)(unsigned long);
extern "C" int __cdecl port_test_bridge_main(int argc, char **argv) __asm__("main");
extern "C" int __cdecl port_test_bridge_main(int argc, char **argv)
{
	unsigned long sp0, sp1, sp2, sp3, sp4, sp5;
	unsigned long r1, r2, r3;
	(void)argv;
	if (argc > 99)
		port_test_bridge_kept = port_test_bridge_bad;
	PORT_TEST_SP(sp0);
	r1 = port_test_bridge_s(5, 7);
	PORT_TEST_SP(sp1);
	PORT_TEST_SP(sp2);
	r2 = port_test_bridge_f(2, 3, 4);
	PORT_TEST_SP(sp3);
	PORT_TEST_SP(sp4);
	r3 = PORT_TEST_BRIDGE_CPP ? port_test_bridge_cpp(9, "abc") : 0;
	PORT_TEST_SP(sp5);
	char line[] = "port test: bridge 0000 0000 0000 same\n";
	unsigned long v[3] = { r1, r2, r3 };
	for (int i = 0; i < 3; i++)
		for (int k = 0; k < 4; k++)
			line[18 + i * 5 + 3 - k] = "0123456789abcdef"[(v[i] >> (4 * k)) & 15];
	if (sp0 != sp1 || sp2 != sp3 || sp4 != sp5)
		line[33] = 'D', line[34] = 'I', line[35] = 'F', line[36] = 'F';
	// the other way round: the game names operator delete (never called
	// here), and the port's code releases a block by its Microsoft name
	static char block[8];
	if (argc > 99)
		operator delete(block);
	if (PORT_TEST_BRIDGE_CPP && port_test_bridge_release(block) != 0x51)
		line[33] = 'B', line[34] = 'A', line[35] = 'C', line[36] = 'K';
	// and a Microsoft name a second port file defines itself (the array
	// form): the first port file's call by that name goes to the game's
	// function, and the second file's own call stays with its own
	if (argc > 99)
		operator delete[](block);
	if (PORT_TEST_BRIDGE_CPP && (port_test_bridge_release_array(block) != 0x61 ||
	                             port_test_bridge_own_release_array(block) != 0x71))
		line[33] = 'S', line[34] = 'I', line[35] = 'D', line[36] = 'E';
	// a global of this file's that the port's code fills by its Microsoft
	// name, and one the port names as a number of another size (left alone)
	if (PORT_TEST_BRIDGE_CPP && (port_test_bridge_fill(argc > 99) != 1 || port_test_bridge_level != 0x29 ||
	                             port_test_bridge_wide != 1.5))
		line[33] = 'D', line[34] = 'A', line[35] = 'T', line[36] = 'A';
	write(1, line, sizeof(line) - 1);
	return 0;
}
"""
BRIDGE_PORT = r"""
/* generated by port/link/link_test.py: port code that defines each call
   under its Microsoft name only, as the runtimes' PORT_EXPORT does */
unsigned long __attribute__((stdcall)) bridge_s(unsigned long a, unsigned long b) __asm__("_port_test_bridge_s@8");
unsigned long __attribute__((stdcall)) bridge_s(unsigned long a, unsigned long b) { return a * 16 + b; }
unsigned long __attribute__((fastcall)) bridge_f(unsigned long a, unsigned long b, unsigned long c)
	__asm__("@port_test_bridge_f@12");
unsigned long __attribute__((fastcall)) bridge_f(unsigned long a, unsigned long b, unsigned long c)
{
	return a * 256 + b * 16 + c;
}
unsigned long __attribute__((stdcall)) bridge_bad(unsigned long a, unsigned long b) __asm__("_port_test_bridge_bad@8");
unsigned long __attribute__((stdcall)) bridge_bad(unsigned long a, unsigned long b) { return a + b; }
unsigned long __attribute__((stdcall)) bridge_cpp(unsigned long a, char const *b)
	__asm__("?port_test_bridge_cpp@@YGKKPBD@Z");
unsigned long __attribute__((stdcall)) bridge_cpp(unsigned long a, char const *b)
{
	return a * 256 + (unsigned char)b[2];
}
/* the other way round: this file releases a block by operator delete's
   Microsoft name, as port/library's page allocator does, and defines the
   game's operator delete as port/link/game_runtime.c does for a
   Linux-named link (the prefix and the Itanium name) */
static unsigned long bridge_released;
void port_game__ZdlPv(void *block) { bridge_released = 0x50 + (block != 0); }
extern void bridge_ms_delete(void *block) __asm__("??3@YAXPAX@Z");
unsigned long port_test_bridge_release(void *block) { bridge_ms_delete(block); return bridge_released; }
/* the array form: the game's, defined the same way, and this file's call
   by the Microsoft name, which the second port file below defines */
void port_game__ZdaPv(void *block) { bridge_released = 0x60 + (block != 0); }
extern void bridge_ms_delete_array(void *block) __asm__("??_V@YAXPAX@Z");
unsigned long port_test_bridge_release_array(void *block) { bridge_ms_delete_array(block); return bridge_released; }
/* a global of the game's this file fills by its Microsoft name, as
   port/library's start-up loader does, and one it names as a float where
   the game's is a double (never touched: the bridge leaves that one alone) */
extern long bridge_level __asm__("?port_test_bridge_level@@3JA");
extern float bridge_wide __asm__("?port_test_bridge_wide@@3MA");
unsigned long port_test_bridge_fill(int both)
{
	bridge_level = 0x29;
	if (both)
		bridge_wide = 2.0f;
	return 1;
}
"""
BRIDGE_SECOND = r"""
/* generated by port/link/link_test.py: a second port file that defines the
   array form under its Microsoft name itself, as the compiler layer does
   for a link whose game objects carry Microsoft names, and calls it */
static unsigned long second_released;
void second_delete_array(void *block) __asm__("??_V@YAXPAX@Z");
void __attribute__((noinline)) second_delete_array(void *block) { second_released = 0x70 + (block != 0); }
unsigned long port_test_bridge_own_release_array(void *block) { second_delete_array(block); return second_released; }
"""

# the members (Linux names): a game file with an object whose table it
# builds by hand from standard calls, as src/string_format_and_virtual_memory.cpp does, and a
# class the port's C code implements under Microsoft names, as port/library's
# page allocator is (src/network_memory_initialize.cpp: the game emits a partial, weak
# table for the derived class, and other files call later slots)
MEMBERS_GAME = r"""
// generated by port/link/link_test.py
extern "C" int __cdecl write(int fd, const void *data, unsigned long size);
#define PORT_TEST_SP(v) __asm__ __volatile__("movl %%esp, %0" : "=r"(v))
inline void *operator new(__SIZE_TYPE__, void *where) { return where; }

class port_test_allocator
{
public:
	virtual long add(long a) { return 0; }
	virtual long mul(long a, long b) { return 0; }
};
long __stdcall port_test_add(long a) { return a + 1; }
long __stdcall port_test_mul(long a, long b) { return a * b; }
struct port_test_callbacks
{
	long (__stdcall *add)(long);
	long (__stdcall *mul)(long, long);
};
extern const port_test_callbacks port_test_callbacks_table = { port_test_add, port_test_mul };
const void *port_test_hand_object = (const void *)&port_test_callbacks_table;
port_test_allocator *volatile port_test_hand = (port_test_allocator *)&port_test_hand_object;

class port_test_library
{
public:
	port_test_library(long a);
	virtual long v0() { return 0; }
	long value;
};
class port_test_view : public port_test_library
{
public:
	virtual long v0() { return 1; }
	__forceinline port_test_view(long a) : port_test_library(a) {}
};
/* the view of the same object another file has: the slots the port fills */
class port_test_view3
{
public:
	virtual long v0();
	virtual long v1(long a);
	virtual long v2(long a, long b);
};
/* a class whose table the port writes and whose destructor is virtual: one
   slot there, two in the host's layout, so its table must be left alone */
class port_test_counted
{
public:
	virtual ~port_test_counted() {}
	virtual long v1() { return 2; }
};
port_test_counted port_test_counted_object;
class port_test_device
{
public:
	long scale(long b);
	static long count;
	long value;
};

extern "C" int __cdecl port_test_members_main(int argc, char **argv) __asm__("main");
extern "C" int __cdecl port_test_members_main(int argc, char **argv)
{
	unsigned long sp[6];
	long r[6];
	char buffer[sizeof(port_test_view)];
	port_test_device device;
	(void)argc;
	(void)argv;
	PORT_TEST_SP(sp[0]);
	r[0] = port_test_hand->add(5);
	r[1] = port_test_hand->mul(6, 7);
	PORT_TEST_SP(sp[1]);
	port_test_view *view = new (buffer) port_test_view(5);
	port_test_view3 *volatile three = (port_test_view3 *)view;
	PORT_TEST_SP(sp[2]);
	r[2] = three->v1(2);
	r[3] = three->v2(3, 4);
	PORT_TEST_SP(sp[3]);
	device.value = 9;
	PORT_TEST_SP(sp[4]);
	r[4] = device.scale(3);
	PORT_TEST_SP(sp[5]);
	r[5] = port_test_device::count;
	char line[] = "port test: members 0000 0000 0000 0000 0000 0000 same\n";
	for (int i = 0; i < 6; i++)
		for (int k = 0; k < 4; k++)
			line[19 + i * 5 + 3 - k] = "0123456789abcdef"[(r[i] >> (4 * k)) & 15];
	if (sp[0] != sp[1] || sp[2] != sp[3] || sp[4] != sp[5])
		line[49] = 'D', line[50] = 'I', line[51] = 'F', line[52] = 'F';
	write(1, line, sizeof(line) - 1);
	return 0;
}
"""
# The game's C runtime calls (port/link/game_runtime.c): a game file that
# calls each name the file defines as the game does (through port/compat's
# headers; memcpy as the copy of an aggregate the compiler makes itself,
# atexit as the registration of a static object's destructor, which clang's
# code for the Microsoft targets makes), checks the meaning the game relies
# on and the stack pointer around each call, and says how often it called
# each name; the names no run reaches it also calls with edge cases and
# holds to the host library's own results (RUNTIME_HOST). Run with
# PORT_TEST_LINGER set it waits a moment at the end, so port/link.py's
# reader takes the counters' last values.
RUNTIME_GAME = r"""
// generated by port/link/link_test.py
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <stdlib.h>
#include <time.h>
extern "C" int __cdecl snprintf(char *buffer, unsigned long size, const char *format, ...);
extern "C" int __cdecl write(int fd, const void *data, unsigned long size);
extern "C" char *__cdecl getenv(const char *name);
extern "C" int __cdecl usleep(unsigned long microseconds);
#define PORT_TEST_SP(v) __asm__ __volatile__("movl %%esp, %0" : "=r"(v))

static void say(const char *text)
{
	unsigned long n = 0;
	while (text[n])
		n++;
	write(1, text, n);
}

static void report(const char *name, int calls, bool good, bool same_sp, const char *detail)
{
	char line[256];
	snprintf(line, sizeof(line), "%s %s calls %d sp %s%s%s\n", name, good ? "ok" : "FAIL", calls,
		same_sp ? "same" : "differs", detail[0] ? " " : "", detail);
	say(line);
}

/* A call from a stack 4 bytes past a 16-byte boundary, as the game's code
   can make one (its stack is kept 4-byte aligned only): the 16 bytes of
   arguments copied to the stack's top, the function called through its
   address, the stack put back; what it returns in EDX:EAX, or the x87
   stack's top stored through top when that is not null. A wrapper that
   takes its arguments for 16-byte aligned faults here (link.py's images
   have the runtime's fix-up; this test's has none, so the run ends). */
static unsigned long long off_boundary_call(unsigned long function, const unsigned long *arguments, double *top)
{
	unsigned long eax = function, edx = 0;
	const unsigned long *ecx = arguments;
	if (top)
		__asm__ __volatile__(
			"movl %%esp, %%esi\n\t"
			"andl $-16, %%esp\n\t"
			"subl $28, %%esp\n\t"
			"movl 0(%%ecx), %%edx\n\tmovl %%edx, 0(%%esp)\n\t"
			"movl 4(%%ecx), %%edx\n\tmovl %%edx, 4(%%esp)\n\t"
			"movl 8(%%ecx), %%edx\n\tmovl %%edx, 8(%%esp)\n\t"
			"movl 12(%%ecx), %%edx\n\tmovl %%edx, 12(%%esp)\n\t"
			"call *%%eax\n\t"
			"fstpl (%%edi)\n\t"
			"movl %%esi, %%esp"
			: "+a"(eax), "+d"(edx), "+c"(ecx)
			: "D"(top)
			: "esi", "memory", "cc", "xmm0", "xmm1", "xmm2", "xmm3", "xmm4", "xmm5", "xmm6", "xmm7");
	else
		__asm__ __volatile__(
			"movl %%esp, %%esi\n\t"
			"andl $-16, %%esp\n\t"
			"subl $28, %%esp\n\t"
			"movl 0(%%ecx), %%edx\n\tmovl %%edx, 0(%%esp)\n\t"
			"movl 4(%%ecx), %%edx\n\tmovl %%edx, 4(%%esp)\n\t"
			"movl 8(%%ecx), %%edx\n\tmovl %%edx, 8(%%esp)\n\t"
			"movl 12(%%ecx), %%edx\n\tmovl %%edx, 12(%%esp)\n\t"
			"call *%%eax\n\t"
			"movl %%esi, %%esp"
			: "+a"(eax), "+d"(edx), "+c"(ecx)
			:
			: "esi", "memory", "cc", "xmm0", "xmm1", "xmm2", "xmm3", "xmm4", "xmm5", "xmm6", "xmm7");
	return ((unsigned long long)edx << 32) | eax;
}

/* the arguments come through volatile objects, so the compiler folds no call */
static volatile double v_half = 0.5, v_one = 1.0, v_two = 2.0, v_three = 3.0, v_ten = 10.0;
static volatile long v_count = 37;
static const char *volatile v_version = "version", *volatile v_version2 = "versioN", *volatile v_halo = "halo";
static const char *volatile v_two_words = "halo two", *volatile v_too = "halo too";

struct port_test_block { unsigned char bytes[1024]; };
static port_test_block block_a, block_b;

static void t_memset(void)
{
	static unsigned char buffer[64];
	long a, b;
	buffer[37] = 7;
	PORT_TEST_SP(a);
	void *r = memset(buffer, 0x5a, (size_t)v_count);
	PORT_TEST_SP(b);
	bool good = r == buffer && buffer[0] == 0x5a && buffer[36] == 0x5a && buffer[37] == 7;
	report("memset", 1, good, a == b, "");
}

static void t_memcpy(void)
{
	long a, b;
	for (int i = 0; i < 1024; i++)
		block_a.bytes[i] = (unsigned char)(i * 7);
	PORT_TEST_SP(a);
	block_b = block_a;          /* the compiler's own copy: a call of memcpy */
	PORT_TEST_SP(b);
	bool good = block_b.bytes[0] == 0 && block_b.bytes[1023] == (unsigned char)(1023 * 7) &&
		block_b.bytes[500] == (unsigned char)(500 * 7);
	report("memcpy", 1, good, a == b, "");
}

static void t_memmove(void)
{
	static char text[16] = "abcdefgh";
	long a, b;
	PORT_TEST_SP(a);
	void *r = memmove(text + 2, text, (size_t)(v_count - 31));
	PORT_TEST_SP(b);
	bool good = r == text + 2 && text[0] == 'a' && text[1] == 'b' && text[2] == 'a' && text[7] == 'f';
	report("memmove", 1, good, a == b, "overlapping, upward");
}

static void t_memcmp(void)
{
	long a, b, c, d;
	PORT_TEST_SP(a);
	int same = memcmp(v_two_words, v_two_words, 8);
	PORT_TEST_SP(b);
	PORT_TEST_SP(c);
	int other = memcmp(v_two_words, v_too, 8);
	PORT_TEST_SP(d);
	report("memcmp", 2, same == 0 && other != 0, a == b && c == d, "zero for equal blocks only");
}

static void t_strcmp(void)
{
	long a, b, c, d;
	PORT_TEST_SP(a);
	int same = strcmp(v_version, v_version);
	PORT_TEST_SP(b);
	PORT_TEST_SP(c);
	int other = strcmp(v_version, v_version2);
	PORT_TEST_SP(d);
	report("strcmp", 2, same == 0 && other != 0, a == b && c == d, "zero for equal text only");
}

static void t_strlen(void)
{
	long a, b;
	PORT_TEST_SP(a);
	size_t n = strlen(v_halo);
	PORT_TEST_SP(b);
	report("strlen", 1, n == 4, a == b, "");
}

static void t_strncpy(void)
{
	static char field[8];
	long a, b, c, d;
	for (int i = 0; i < 8; i++)
		field[i] = 'x';
	PORT_TEST_SP(a);
	strncpy(field, v_halo + 2, 5);
	PORT_TEST_SP(b);
	bool padded = field[0] == 'l' && field[1] == 'o' && !field[2] && !field[3] && !field[4] && field[5] == 'x';
	PORT_TEST_SP(c);
	char *r = strncpy(field, v_two_words, 5);
	PORT_TEST_SP(d);
	bool full = r == field && field[4] == ' ' && field[5] == 'x';
	report("strncpy", 2, padded && full, a == b && c == d, "pads with zeros; a full field gets none");
}

static void t_strrchr(void)
{
	static const char *volatile path = "maps\\ui\\main";
	long a, b;
	PORT_TEST_SP(a);
	const char *r = strrchr(path, '\\');
	PORT_TEST_SP(b);
	report("strrchr", 1, r == path + 7, a == b, "the last separator");
}

static void t_strspn(void)
{
	long a, b;
	PORT_TEST_SP(a);
	static const char *volatile text = " \t x y", *volatile delimiters = " \t";
	size_t n = strspn(text, delimiters);
	PORT_TEST_SP(b);
	report("strspn", 1, n == 3, a == b, "");
}

static void t_strpbrk(void)
{
	static const char *volatile text = "abc,def;g", *volatile delimiters = ";,";
	long a, b;
	PORT_TEST_SP(a);
	const char *r = strpbrk(text, delimiters);
	PORT_TEST_SP(b);
	report("strpbrk", 1, r == text + 3, a == b, "");
}

static void t_strstr(void)
{
	static const char *volatile text = "objects\\scenery\\crate", *volatile part = "scenery", *volatile none = "vehicle";
	long a, b, c, d;
	PORT_TEST_SP(a);
	const char *r = strstr(text, part);
	PORT_TEST_SP(b);
	PORT_TEST_SP(c);
	const char *n = strstr(text, none);
	PORT_TEST_SP(d);
	report("strstr", 2, r == text + 8 && n == 0, a == b && c == d, "the first place, or null");
}

static bool near(double x, double want)
{
	double d = x - want;
	return d < 1e-15 && d > -1e-15;
}

#define PORT_TEST_MATH(name, call, check, detail) \
	static void t_##name(void) \
	{ \
		long a, b; \
		char text[96]; \
		PORT_TEST_SP(a); \
		double r = call; \
		PORT_TEST_SP(b); \
		snprintf(text, sizeof(text), "%.17g %s", r, detail); \
		report(#name, 1, check, a == b, text); \
	}

PORT_TEST_MATH(sqrt, sqrt(v_two + v_one / 4), r == 1.5, "")
PORT_TEST_MATH(sin, sin(v_half - v_half), r == 0.0, "")
PORT_TEST_MATH(cos, cos(v_half - v_half), r == 1.0, "")
PORT_TEST_MATH(tan, tan(v_half - v_half), r == 0.0, "")
PORT_TEST_MATH(acos, acos(-v_one), near(r, 3.141592653589793), "")
PORT_TEST_MATH(atan, atan(v_one), near(r, 0.7853981633974483), "")
PORT_TEST_MATH(exp, exp(v_half - v_half), r == 1.0, "")
extern "C" double __cdecl exp2(double x);   /* the port's compiler makes it of pow(2.0, x) at -O1 and up */
PORT_TEST_MATH(exp2, exp2(v_ten), r == 1024.0, "two to the power")
PORT_TEST_MATH(log, log(v_one), r == 0.0, "")
PORT_TEST_MATH(log10, log10(v_ten * v_ten * v_ten), near(r, 3.0), "")
PORT_TEST_MATH(floor, floor(-v_three / v_two), r == -2.0, "toward minus infinity")
PORT_TEST_MATH(ceil, ceil(-v_three / v_two), r == -1.0, "toward plus infinity")
/* the two-argument ones, 16 bytes of arguments: called again from a stack
   4 bytes off a 16-byte boundary (off_boundary_call), the same result */
#define PORT_TEST_MATH2(name, x_value, y_value, check, detail) \
	static void t_##name(void) \
	{ \
		long a, b; \
		char text[128]; \
		union { double d[2]; unsigned long u[4]; } arguments; \
		double off = 0.0; \
		double (__cdecl *function)(double, double) = name; \
		arguments.d[0] = x_value; \
		arguments.d[1] = y_value; \
		PORT_TEST_SP(a); \
		double r = name(arguments.d[0], arguments.d[1]); \
		PORT_TEST_SP(b); \
		off_boundary_call((unsigned long)function, arguments.u, &off); \
		snprintf(text, sizeof(text), "%.17g %s%sagain from a stack 4 bytes off 16, %s", r, detail, \
			detail[0] ? "; " : "", off == r ? "the same" : "differs"); \
		report(#name, 2, (check) && off == r, a == b, text); \
	}

PORT_TEST_MATH2(atan2, v_one, -v_one, near(r, 2.356194490192345), "the second quadrant")
PORT_TEST_MATH2(pow, v_two, v_ten, r == 1024.0, "")
PORT_TEST_MATH2(fmod, -v_ten + v_three, v_three, r == -1.0, "the sign of the first argument")

static void t_time(void)
{
	long a, b, c, d;
	long stored = 0;
	PORT_TEST_SP(a);
	long now = (long)time(0);
	PORT_TEST_SP(b);
	PORT_TEST_SP(c);
	long again = (long)time((time_t *)&stored);
	PORT_TEST_SP(d);
	char text[64];
	snprintf(text, sizeof(text), "%ld", now);
	report("time", 2, now > 0 && again >= now && again - now < 5 && stored == again, a == b && c == d, text);
}

/* atexit: two static objects with destructors register them in this order
   while the static constructors run (clang's code for the Microsoft
   targets calls atexit for each); the C library runs them in reverse */
struct port_test_static
{
	const char *name;
	port_test_static(const char *n) : name(n) {}
	~port_test_static() { say("atexit ran "); say(name); say("\n"); }
};
static port_test_static first_static("first"), second_static("second");

static void t_atexit(void)
{
	report("atexit", 2, first_static.name[0] == 'f' && second_static.name[0] == 's', true,
		"registered before main; see the lines after the run");
}

/* The names no run with the game's data has reached yet: each is called as
   the game calls it and with edge cases, and each result is compared with
   the host library's own function given the same arguments, called from
   host code (runtime-host.c, the port_test_host_ functions). One record a
   name: how often the game file called it, whether every call kept the
   stack pointer, and the line of the first check that failed. Comparisons
   read through volatile pointers, so no compiler makes them a call. */
extern "C" {
double __cdecl port_test_host_asin(double x);
int __cdecl port_test_host_atoi(const char *text);
void *__cdecl port_test_host_calloc(size_t count, size_t size);
void __cdecl port_test_host_free(void *address);
FILE *__cdecl port_test_host_fopen(const char *name, const char *mode);
int __cdecl port_test_host_fclose(FILE *file);
int __cdecl port_test_host_fflush(FILE *file);
char *__cdecl port_test_host_fgets(char *text, int count, FILE *file);
size_t __cdecl port_test_host_fread(void *data, size_t size, size_t count, FILE *file);
size_t __cdecl port_test_host_fwrite(const void *data, size_t size, size_t count, FILE *file);
int __cdecl port_test_host_fseek(FILE *file, long offset, int origin);
long __cdecl port_test_host_ftell(FILE *file);
int __cdecl port_test_host_fscanf_none(FILE *file, const char *format);
int __cdecl port_test_host_fscanf_long(FILE *file, const char *format, long *value);
int __cdecl port_test_host_printf_text(const char *format, const char *text);
int __cdecl port_test_host_sprintf_byte(char *buffer, const char *format, int byte, int separator);
int __cdecl port_test_host_sprintf_width(char *buffer, const char *format, int width, const char *text);
int __cdecl port_test_host_vsprintf(char *buffer, const char *format, va_list arguments);
char *__cdecl port_test_host_strchr(const char *text, int character);
char *__cdecl port_test_host_strcpy(char *destination, const char *source);
int __cdecl port_test_host_strncmp(const char *a, const char *b, size_t count);
}

enum
{
	n_asin, n_atoi, n_calloc, n_free, n_fclose, n_fflush, n_fgets, n_fread, n_fscanf, n_fseek, n_ftell,
	n_fwrite, n_printf, n_sprintf, n_vsprintf, n_strchr, n_strcpy, n_strncmp, n_count
};
static const char *const host_names[n_count] = {
	"asin", "atoi", "calloc", "free", "fclose", "fflush", "fgets", "fread", "fscanf", "fseek", "ftell",
	"fwrite", "printf", "sprintf", "vsprintf", "strchr", "strcpy", "strncmp",
};
static int host_calls[n_count], host_bad_line[n_count];
static bool host_sp_differs[n_count];

/* one call of a name by the game file, the stack pointer read around it */
#define GAME_CALL(n, statement) \
	do { \
		long sp_a_, sp_b_; \
		PORT_TEST_SP(sp_a_); \
		statement; \
		PORT_TEST_SP(sp_b_); \
		host_calls[n]++; \
		if (sp_a_ != sp_b_) \
			host_sp_differs[n] = true; \
	} while (0)
#define CHECK(n, condition) \
	do { \
		if (!(condition) && !host_bad_line[n]) \
			host_bad_line[n] = __LINE__; \
	} while (0)

static bool same_bytes(const void *a, const void *b, unsigned long count)
{
	const volatile unsigned char *x = (const volatile unsigned char *)a, *y = (const volatile unsigned char *)b;
	for (unsigned long i = 0; i < count; i++)
		if (x[i] != y[i])
			return false;
	return true;
}

static bool all_zero(const void *a, unsigned long count)
{
	const volatile unsigned char *x = (const volatile unsigned char *)a;
	for (unsigned long i = 0; i < count; i++)
		if (x[i])
			return false;
	return true;
}

static void fill(void *a, unsigned long count, int value)
{
	volatile unsigned char *x = (volatile unsigned char *)a;
	for (unsigned long i = 0; i < count; i++)
		x[i] = (unsigned char)value;
}

static int sign(int x)
{
	return x < 0 ? -1 : x > 0;
}

static bool same_double(double a, double b)
{
	if (a != a || b != b)
		return a != a && b != b;     /* not a number: both */
	return same_bytes(&a, &b, sizeof(a));
}

static void t_asin(void)
{
	static volatile double inputs[] = { 0.5, 1.0, -1.0, 0.0, 1e-300, -0.25, 1.5 };
	double r = 0;
	for (unsigned i = 0; i < sizeof(inputs) / sizeof(inputs[0]); i++) {
		double x = inputs[i];
		GAME_CALL(n_asin, r = asin(x));
		CHECK(n_asin, same_double(r, port_test_host_asin(x)));
		if (i == 1)
			CHECK(n_asin, r > 1.5707963267948 && r < 1.5707963267949);   /* a right angle */
		if (i == 6)
			CHECK(n_asin, r != r);                                         /* past 1: not a number */
	}
}

static void t_atoi(void)
{
	static const char *volatile texts[] = { "1024", "  -42x", "+7", "", "abc", "2147483647", "0010", "\t\n 5", "-0" };
	static const int want[] = { 1024, -42, 7, 0, 0, 2147483647, 10, 5, 0 };
	for (unsigned i = 0; i < sizeof(texts) / sizeof(texts[0]); i++) {
		int r = 0;
		GAME_CALL(n_atoi, r = atoi(texts[i]));
		CHECK(n_atoi, r == port_test_host_atoi(texts[i]) && r == want[i]);
	}
}

/* calloc and free: zlib's default allocator and release; the blocks of the
   game's and the host's calls are of one heap, so each frees the other's */
static void t_calloc_free(void)
{
	static volatile size_t three = 3, five = 5, none = 0, four = 4, big = 0x10000, big2 = 0x10001;
	void *block = 0, *empty = 0, *huge = (void *)1;
	GAME_CALL(n_calloc, block = calloc(three, five));
	CHECK(n_calloc, block != 0 && all_zero(block, 15));
	void *host_block = port_test_host_calloc(three, five);
	CHECK(n_calloc, host_block != 0 && all_zero(host_block, 15));
	if (block)
		fill(block, 15, 0x5a);
	GAME_CALL(n_calloc, empty = calloc(none, four));
	void *host_empty = port_test_host_calloc(none, four);
	CHECK(n_calloc, (empty == 0) == (host_empty == 0));
	GAME_CALL(n_calloc, huge = calloc(big, big2));      /* the product is past 32 bits: no room */
	CHECK(n_calloc, huge == 0 && port_test_host_calloc(big, big2) == 0);
	static void *volatile null_block = 0;               /* a constant null GCC leaves uncalled */
	GAME_CALL(n_free, free(null_block));
	GAME_CALL(n_free, free(block));
	GAME_CALL(n_free, free(host_block));                 /* a block of the host's calloc */
	GAME_CALL(n_free, free(empty));
	port_test_host_free(host_empty);
	void *again = 0;
	GAME_CALL(n_calloc, again = calloc(three, five));   /* the heap still serves zeroed blocks */
	CHECK(n_calloc, again != 0 && all_zero(again, 15));
	port_test_host_free(again);                        /* and the host frees the game's */
}

static void t_strchr(void)
{
	static const char *volatile text = "maps\\qrs\xe9.";
	static volatile int characters[] = { '\\', 'z', 0, (int)(char)0xe9, 0x100 + '.', 'm' };
	static const int want[] = { 4, -1, 10, 8, 9, 0 };
	for (unsigned i = 0; i < sizeof(characters) / sizeof(characters[0]); i++) {
		char *r = 0;
		GAME_CALL(n_strchr, r = strchr(text, characters[i]));
		CHECK(n_strchr, r == port_test_host_strchr(text, characters[i]) &&
			r == (want[i] < 0 ? (char *)0 : (char *)text + want[i]));
	}
}

static void t_strcpy(void)
{
	static const char *volatile texts[] = { "", "halo two", "a" };
	char mine[16], host[16];
	for (unsigned i = 0; i < sizeof(texts) / sizeof(texts[0]); i++) {
		char *r = 0;
		fill(mine, sizeof(mine), 'x');
		fill(host, sizeof(host), 'x');
		GAME_CALL(n_strcpy, r = strcpy(mine, texts[i]));
		char *h = port_test_host_strcpy(host, texts[i]);
		CHECK(n_strcpy, r == mine && h == host && same_bytes(mine, host, sizeof(mine)));
	}
	CHECK(n_strcpy, mine[0] == 'a' && mine[1] == 0 && mine[2] == 'x');   /* nothing past the zero */
}

static void t_strncmp(void)
{
	struct pair { const char *a, *b; unsigned long count; int want; };
	static const pair pairs[] = {
		{ "abc", "abd", 2, 0 }, { "abc", "abd", 3, -1 }, { "\xe9", "z", 1, 1 }, { "z", "\xe9", 1, -1 },
		{ "ab", "abc", 3, -1 }, { "abc", "abc", 0, 0 }, { "gamertag\0x", "gamertag\0y", 16, 0 },
		{ "Halo", "halo", 4, -1 },
	};
	static const pair *volatile table = pairs;
	for (unsigned i = 0; i < sizeof(pairs) / sizeof(pairs[0]); i++) {
		int r = 0;
		GAME_CALL(n_strncmp, r = strncmp(table[i].a, table[i].b, table[i].count));
		CHECK(n_strncmp, sign(r) == sign(port_test_host_strncmp(table[i].a, table[i].b, table[i].count)) &&
			sign(r) == table[i].want);
	}
}

/* the launch file (src/game_loop.cpp): two words skipped, the third line
   read with its end; then a number scanned, a short read, and the end */
static void t_launch_file(void)
{
	static const char *volatile skip = "%*s\n%*s\n", *volatile number = "%ld";
	static const char launch[] = "map_name\r\nscenario\r\nscript_one\r\n  -123 rest of it\n";
	FILE *w = port_test_host_fopen("runtime-launch.txt", "wb");
	port_test_host_fwrite(launch, 1, sizeof(launch) - 1, w);
	port_test_host_fclose(w);
	w = port_test_host_fopen("runtime-empty.txt", "wb");
	port_test_host_fclose(w);
	FILE *mine = port_test_host_fopen("runtime-launch.txt", "r"), *host = port_test_host_fopen("runtime-launch.txt", "r");
	CHECK(n_fscanf, mine != 0 && host != 0);
	if (!mine || !host)
		return;
	char line[256], host_line[256];
	int r = -2;
	char *g = 0;
	long value = 0, host_value = 0;
	GAME_CALL(n_fscanf, r = fscanf(mine, skip));
	CHECK(n_fscanf, r == 0 && r == port_test_host_fscanf_none(host, skip));
	fill(line, sizeof(line), 'x');
	fill(host_line, sizeof(host_line), 'x');
	GAME_CALL(n_fgets, g = fgets(line, 255, mine));
	char *h = port_test_host_fgets(host_line, 255, host);
	CHECK(n_fgets, g == line && h == host_line && same_bytes(line, host_line, sizeof(line)) &&
		same_bytes(line, "script_one\r\n", 13));        /* the line's end kept */
	GAME_CALL(n_fscanf, r = fscanf(mine, number, &value));
	CHECK(n_fscanf, r == 1 && value == -123 && r == port_test_host_fscanf_long(host, number, &host_value) &&
		host_value == value);
	GAME_CALL(n_fgets, g = fgets(line, 5, mine));       /* four characters and a zero */
	h = port_test_host_fgets(host_line, 5, host);
	CHECK(n_fgets, g == line && h == host_line && same_bytes(line, host_line, 5) && same_bytes(line, " res", 5));
	GAME_CALL(n_fgets, g = fgets(line, 255, mine));
	h = port_test_host_fgets(host_line, 255, host);
	CHECK(n_fgets, g == line && same_bytes(line, "t of it\n", 9) && same_bytes(line, host_line, 9));
	GAME_CALL(n_fgets, g = fgets(line, 255, mine));     /* the end: null */
	CHECK(n_fgets, g == 0 && port_test_host_fgets(host_line, 255, host) == 0);
	GAME_CALL(n_fscanf, r = fscanf(mine, skip));         /* the end: EOF, not 0 */
	CHECK(n_fscanf, r == -1 && r == port_test_host_fscanf_none(host, skip));
	GAME_CALL(n_fclose, r = fclose(mine));
	CHECK(n_fclose, r == 0 && port_test_host_fclose(host) == 0);
	FILE *empty = port_test_host_fopen("runtime-empty.txt", "r");
	FILE *host_empty = port_test_host_fopen("runtime-empty.txt", "r");
	GAME_CALL(n_fscanf, r = fscanf(empty, skip));
	CHECK(n_fscanf, r == -1 && r == port_test_host_fscanf_none(host_empty, skip));
	GAME_CALL(n_fclose, r = fclose(empty));
	CHECK(n_fclose, r == 0 && port_test_host_fclose(host_empty) == 0);
	/* a file that ends before its third line: whatever the skip answers,
	   the game's whole test finds no line, so it reads no name */
	static const char *const shorts[] = { "", "map_name", "map_name\r\n", "map_name\r\nscenario", "map_name\r\nscenario\r\n" };
	for (unsigned i = 0; i < sizeof(shorts) / sizeof(shorts[0]); i++) {
		unsigned long length = 0;
		while (((const volatile char *)shorts[i])[length])
			length++;
		w = port_test_host_fopen("runtime-short.txt", "wb");
		port_test_host_fwrite(shorts[i], 1, length, w);
		port_test_host_fclose(w);
		FILE *brief = port_test_host_fopen("runtime-short.txt", "r");
		GAME_CALL(n_fscanf, r = fscanf(brief, skip));
		GAME_CALL(n_fgets, g = fgets(line, 255, brief));
		CHECK(n_fgets, g == 0);
		GAME_CALL(n_fclose, r = fclose(brief));
	}
}

/* the debug file writer and reader (src/havok_stdio_writer.cpp,
   src/havok_stdio_reader.cpp): "wb" and "rb", single bytes, seeks from the
   start (0), the place (1) and the end (2), the place told, a flush, and
   a read past the end; the game's file and the host's written alike */
static void t_debug_files(void)
{
	static const char data[] = "0123456789";
	FILE *mine = port_test_host_fopen("runtime-debug-a.bin", "wb");
	FILE *host = port_test_host_fopen("runtime-debug-b.bin", "wb");
	CHECK(n_fwrite, mine != 0 && host != 0);
	if (!mine || !host)
		return;
	size_t n = 99;
	int r = -2;
	long t = -2;
	GAME_CALL(n_fwrite, n = fwrite(data, 1, 10, mine));
	CHECK(n_fwrite, n == 10 && n == port_test_host_fwrite(data, 1, 10, host));
	GAME_CALL(n_fwrite, n = fwrite(data, 1, 0, mine));   /* nothing: 0, which the game takes as the end */
	CHECK(n_fwrite, n == 0 && n == port_test_host_fwrite(data, 1, 0, host));
	GAME_CALL(n_ftell, t = ftell(mine));
	CHECK(n_ftell, t == 10 && t == port_test_host_ftell(host));
	GAME_CALL(n_fseek, r = fseek(mine, 2, 0));
	CHECK(n_fseek, r == 0 && r == port_test_host_fseek(host, 2, 0));
	GAME_CALL(n_ftell, t = ftell(mine));
	CHECK(n_ftell, t == 2 && t == port_test_host_ftell(host));
	{
		/* from a stack 4 bytes off a 16-byte boundary: four arguments, 16 bytes */
		size_t (__cdecl *function)(const void *, size_t, size_t, FILE *) = fwrite;
		unsigned long arguments[4] = { (unsigned long)"XY", 1, 2, (unsigned long)mine };
		GAME_CALL(n_fwrite, n = (size_t)off_boundary_call((unsigned long)function, arguments, 0));
	}
	CHECK(n_fwrite, n == 2 && n == port_test_host_fwrite("XY", 1, 2, host));
	GAME_CALL(n_fseek, r = fseek(mine, 0, 2));
	CHECK(n_fseek, r == 0 && r == port_test_host_fseek(host, 0, 2));
	GAME_CALL(n_ftell, t = ftell(mine));
	CHECK(n_ftell, t == 10 && t == port_test_host_ftell(host));
	GAME_CALL(n_fseek, r = fseek(mine, -3, 1));
	CHECK(n_fseek, r == 0 && r == port_test_host_fseek(host, -3, 1));
	GAME_CALL(n_ftell, t = ftell(mine));
	CHECK(n_ftell, t == 7 && t == port_test_host_ftell(host));
	GAME_CALL(n_fseek, r = fseek(mine, -20, 0));          /* before the start: refused, the place kept */
	CHECK(n_fseek, r != 0 && (r != 0) == (port_test_host_fseek(host, -20, 0) != 0));
	GAME_CALL(n_ftell, t = ftell(mine));
	CHECK(n_ftell, t == 7 && t == port_test_host_ftell(host));
	GAME_CALL(n_fflush, r = fflush(mine));
	CHECK(n_fflush, r == 0 && r == port_test_host_fflush(host));
	/* flushed: a reader of the same file sees all ten bytes */
	FILE *peek = port_test_host_fopen("runtime-debug-a.bin", "rb");
	char bytes[16], host_bytes[16];
	GAME_CALL(n_fread, n = fread(bytes, 1, 16, peek));
	CHECK(n_fflush, n == 10 && same_bytes(bytes, "01XY456789", 10));
	GAME_CALL(n_fclose, r = fclose(peek));
	GAME_CALL(n_fclose, r = fclose(mine));
	CHECK(n_fclose, r == 0 && port_test_host_fclose(host) == 0);
	mine = port_test_host_fopen("runtime-debug-a.bin", "rb");
	host = port_test_host_fopen("runtime-debug-b.bin", "rb");
	fill(bytes, sizeof(bytes), 0);
	fill(host_bytes, sizeof(host_bytes), 0);
	GAME_CALL(n_fread, n = fread(bytes, 1, 4, mine));
	CHECK(n_fread, n == 4 && n == port_test_host_fread(host_bytes, 1, 4, host) && same_bytes(bytes, host_bytes, 16));
	GAME_CALL(n_fseek, r = fseek(mine, 8, 0));
	CHECK(n_fseek, r == 0 && r == port_test_host_fseek(host, 8, 0));
	{
		/* two bytes are left; from a stack 4 bytes off a 16-byte boundary */
		size_t (__cdecl *function)(void *, size_t, size_t, FILE *) = fread;
		unsigned long arguments[4] = { (unsigned long)bytes, 1, 4, (unsigned long)mine };
		GAME_CALL(n_fread, n = (size_t)off_boundary_call((unsigned long)function, arguments, 0));
	}
	CHECK(n_fread, n == 2 && n == port_test_host_fread(host_bytes, 1, 4, host) && same_bytes(bytes, host_bytes, 16));
	GAME_CALL(n_fread, n = fread(bytes, 1, 4, mine));     /* none: 0, the game's end */
	CHECK(n_fread, n == 0 && n == port_test_host_fread(host_bytes, 1, 4, host));
	GAME_CALL(n_ftell, t = ftell(mine));
	CHECK(n_ftell, t == 10 && t == port_test_host_ftell(host));
	GAME_CALL(n_fseek, r = fseek(mine, 0, 0));
	CHECK(n_fseek, r == 0 && r == port_test_host_fseek(host, 0, 0));
	GAME_CALL(n_fread, n = fread(bytes, 4, 3, mine));     /* whole elements only */
	CHECK(n_fread, n == 2 && n == port_test_host_fread(host_bytes, 4, 3, host) && same_bytes(bytes, host_bytes, 16));
	GAME_CALL(n_fclose, r = fclose(mine));
	CHECK(n_fclose, r == 0 && port_test_host_fclose(host) == 0);
}

/* the game's own variadic wrapper (src/havok_string_format_and_compare.cpp), and the host's */
static int __cdecl game_format(char *buffer, const char *format, ...)
{
	va_list arguments;
	int r = 0;
	va_start(arguments, format);
	GAME_CALL(n_vsprintf, r = vsprintf(buffer, format, arguments));
	va_end(arguments);
	return r;
}

static int __cdecl host_format(char *buffer, const char *format, ...)
{
	va_list arguments;
	va_start(arguments, format);
	int r = port_test_host_vsprintf(buffer, format, arguments);
	va_end(arguments);
	return r;
}

static void t_print(void)
{
	static const char *volatile text = "%s", *volatile line = "runtime printf says halo\n", *volatile nothing = "";
	static const char *volatile byte = "%02x%c", *volatile width = "%*s", *volatile hex = "0x%x";
	static const char *volatile mixed = "%s|%d|%c|%5.2s|%%";
	static volatile unsigned long ids[] = { 0, 0x1234, 0xffffffff };
	char mine[32], host[32];
	int r = -2;
	GAME_CALL(n_printf, r = printf(text, line));
	CHECK(n_printf, r == 25 && r == port_test_host_printf_text(text, line));
	GAME_CALL(n_printf, r = printf(text, nothing));
	CHECK(n_printf, r == 0 && r == port_test_host_printf_text(text, nothing));
	static const int bytes[][2] = { { 5, ':' }, { 0xab, 0 }, { 0, ':' } };
	for (unsigned i = 0; i < 3; i++) {
		fill(mine, sizeof(mine), 'x');
		fill(host, sizeof(host), 'x');
		GAME_CALL(n_sprintf, r = sprintf(mine, byte, bytes[i][0], (char)bytes[i][1]));
		CHECK(n_sprintf, r == 3 && r == port_test_host_sprintf_byte(host, byte, bytes[i][0], (char)bytes[i][1]) &&
			same_bytes(mine, host, sizeof(mine)));
	}
	CHECK(n_sprintf, same_bytes(mine, "00:", 4));
	fill(mine, sizeof(mine), 'x');
	fill(host, sizeof(host), 'x');
	GAME_CALL(n_sprintf, r = sprintf(mine, width, 6, "ab"));
	CHECK(n_sprintf, r == 6 && r == port_test_host_sprintf_width(host, width, 6, "ab") &&
		same_bytes(mine, host, sizeof(mine)) && same_bytes(mine, "    ab", 7));
	for (unsigned i = 0; i < 3; i++) {
		fill(mine, sizeof(mine), 'x');
		fill(host, sizeof(host), 'x');
		r = game_format(mine, hex, ids[i]);
		CHECK(n_vsprintf, r == host_format(host, hex, ids[i]) && same_bytes(mine, host, sizeof(mine)));
	}
	CHECK(n_vsprintf, r == 10 && same_bytes(mine, "0xffffffff", 11));
	fill(mine, sizeof(mine), 'x');
	fill(host, sizeof(host), 'x');
	r = game_format(mine, mixed, "halo", -2, 'c', "abc");
	CHECK(n_vsprintf, r == host_format(host, mixed, "halo", -2, 'c', "abc") && same_bytes(mine, host, sizeof(mine)) &&
		same_bytes(mine, "halo|-2|c|   ab|%", 18));
}

#if defined(PORT_TEST_LINUX_NAMES)
/* A Linux-named build's own names (port/link/game_runtime.c's part for
   them, on with PORT_GAME_RUNTIME_LINUX_NAMES): what the game objects of
   GCC and clang's linux target call where the port's compiler calls
   port/compat/msvc_runtime.c's Microsoft-named functions or nothing.
   Each is called as the game's code calls it, edge cases included, and
   held to the host library's own function called from host code
   (runtime-host.c). One record a name, as above. */
extern "C" {
float __cdecl port_test_host_floorf(float x);
float __cdecl port_test_host_floor_float(float x);
void *__cdecl port_test_host_new(size_t size);
void *__cdecl port_test_host_new_array(size_t size);
void __cdecl port_test_host_delete(void *block);
void __cdecl port_test_host_delete_array(void *block);
long long __cdecl port_test_host_divdi3(long long dividend, long long divisor);
unsigned long long __cdecl port_test_host_udivdi3(unsigned long long dividend, unsigned long long divisor);
int __cdecl port_test_host_pure_virtual_status(void);
long long __cdecl __divdi3(long long dividend, long long divisor);   /* the compiler's own helpers, by address */
unsigned long long __cdecl __udivdi3(unsigned long long dividend, unsigned long long divisor);
int __cdecl fork(void);
int __cdecl waitpid(int pid, int *status, int options);
void __cdecl _exit(int status);
int __cdecl setrlimit(int resource, const void *limit);
}

enum
{
	l_floorf, l_new, l_new_array, l_delete, l_delete_array, l_cxa_atexit, l_guard_acquire, l_guard_release,
	l_pure_virtual, l_divdi3, l_udivdi3, l_count
};
static const char *const linux_names[l_count] = {
	"floorf", "_Znwj", "_Znaj", "_ZdlPv", "_ZdaPv", "__cxa_atexit", "__cxa_guard_acquire", "__cxa_guard_release",
	"__cxa_pure_virtual", "__divdi3", "__udivdi3",
};
static int linux_calls[l_count], linux_bad_line[l_count];
static bool linux_sp_differs[l_count];

#define LINUX_CALL(n, statement) \
	do { \
		long sp_a_, sp_b_; \
		PORT_TEST_SP(sp_a_); \
		statement; \
		PORT_TEST_SP(sp_b_); \
		linux_calls[n]++; \
		if (sp_a_ != sp_b_) \
			linux_sp_differs[n] = true; \
	} while (0)
#define LINUX_CHECK(n, condition) \
	do { \
		if (!(condition) && !linux_bad_line[n]) \
			linux_bad_line[n] = __LINE__; \
	} while (0)

static bool same_float(float a, float b)
{
	union { float f; unsigned long u; } x, y;
	x.f = a;
	y.f = b;
	return x.u == y.u || (a != a && b != b);
}

/* floorf: the game's area corners (src/render_device.cpp); a whole number,
   so also port/compat/math.h's float form, floor in double (computed in
   host code: this file's calls of floor are t_floor's, counted). GCC
   expands that form itself and calls floor, so only clang's code is
   tested here. */
static void t_floorf(void)
{
#if defined(__clang__)
	static volatile float values[] = { -1.5f, 2.5f, -0.0f, 0.75f, -0.25f, 1e30f, -1e-30f, 8388609.0f, -8388607.5f,
		16777215.0f, 0.5f, -3.0f };
	static volatile float zero = 0.0f;
	float r = 0.0f;
	for (unsigned i = 0; i < sizeof(values) / sizeof(values[0]); i++) {
		float x = values[i];
		LINUX_CALL(l_floorf, r = floorf(x));
		LINUX_CHECK(l_floorf, same_float(r, port_test_host_floorf(x)) && same_float(r, port_test_host_floor_float(x)));
	}
	float nan = zero / zero;
	LINUX_CALL(l_floorf, r = floorf(nan));
	LINUX_CHECK(l_floorf, r != r && same_float(r, port_test_host_floorf(nan)));
	LINUX_CALL(l_floorf, r = floorf(values[0]));
	LINUX_CHECK(l_floorf, r == -2.0f);
#endif
}

/* operator new and delete: a block of the size asked for, null when there
   is none (the game's new-expressions test for it), as the host's nothrow
   forms; delete and delete[] of such a block and of null */
static volatile size_t v_size = 100, v_zero_size = 0, v_huge = 0xfffffff0u;
static void *volatile v_nothing = 0;

static void t_new_delete(void)
{
	int *p = 0;
	char *a = 0, *z = 0, *huge = 0;
	void *b = 0, *c = 0;
	LINUX_CALL(l_new, p = new int(5));
	LINUX_CHECK(l_new, p != 0 && *p == 5);
	LINUX_CALL(l_delete, delete p);
	LINUX_CALL(l_new_array, a = new char[v_size]);
	LINUX_CHECK(l_new_array, a != 0);
	if (a) {
		fill(a, v_size, 0x5a);
		LINUX_CHECK(l_new_array, a[0] == 0x5a && a[99] == 0x5a);
	}
	LINUX_CALL(l_delete_array, delete[] a);
	/* no bytes: a block of its own, as the host's gives one */
	LINUX_CALL(l_new_array, z = new char[v_zero_size]);
	void *host_z = port_test_host_new_array(0);
	LINUX_CHECK(l_new_array, z != 0 && host_z != 0 && (void *)z != host_z);
	port_test_host_delete_array(host_z);
	LINUX_CALL(l_delete_array, delete[] z);
	LINUX_CALL(l_new, b = operator new(v_zero_size));
	LINUX_CALL(l_new, c = operator new(v_zero_size));
	LINUX_CHECK(l_new, b != 0 && c != 0 && b != c);
	LINUX_CALL(l_delete, operator delete(b));
	LINUX_CALL(l_delete, operator delete(c));
	/* more than the address space holds: null from both, where the host's
	   plain operator new would end the program */
	LINUX_CALL(l_new_array, huge = new char[v_huge]);
	LINUX_CHECK(l_new_array, huge == 0 && port_test_host_new_array(v_huge) == 0);
	LINUX_CALL(l_new, b = operator new(v_huge));
	LINUX_CHECK(l_new, b == 0 && port_test_host_new(v_huge) == 0);
	/* null: nothing to release */
	LINUX_CALL(l_delete, operator delete(v_nothing));
	LINUX_CALL(l_delete_array, operator delete[](v_nothing));
	/* the host's own pair still works beside them */
	void *host_b = port_test_host_new(24);
	LINUX_CHECK(l_new, host_b != 0);
	port_test_host_delete(host_b);
}

/* a function's static initialiser, run once under the guard: the first
   call acquires and releases the guard, the later ones read its byte
   inline and call neither */
static volatile int v_guard_runs;
static int port_test_guard_value(void)
{
	return ++v_guard_runs + 40;
}
static int port_test_guarded(void)
{
	static int value = port_test_guard_value();
	return value;
}

static void t_guard(void)
{
	long a, b, c, d;
	PORT_TEST_SP(a);
	int first = port_test_guarded();
	PORT_TEST_SP(b);
	PORT_TEST_SP(c);
	int second = port_test_guarded();
	PORT_TEST_SP(d);
	linux_calls[l_guard_acquire] = linux_calls[l_guard_release] = 1;
	LINUX_CHECK(l_guard_acquire, first == 41 && second == 41 && v_guard_runs == 1);
	LINUX_CHECK(l_guard_release, first == 41 && second == 41 && v_guard_runs == 1);
	if (a != b || c != d)
		linux_sp_differs[l_guard_acquire] = linux_sp_differs[l_guard_release] = true;
}

/* a pure virtual function's slot, reached from the base class's
   constructor in a child process: the child must end as the host's own
   __cxa_pure_virtual ends one (signal 6, the abort; no core file is
   written: its limit is 0 in both children) */
struct port_test_pure
{
	port_test_pure() { call(); }
	void call() { slot(); }
	virtual void slot() = 0;
};
struct port_test_pure_derived : port_test_pure
{
	void slot() {}
};

static int pure_status = -1, host_pure_status = -1;

static void t_pure_virtual(void)
{
	int pid = fork();
	if (pid == 0) {
		static const unsigned long no_core[2] = { 0, 0 };
		setrlimit(4, no_core);  /* RLIMIT_CORE */
		port_test_pure_derived object;
		(void)object;
		_exit(0);
	}
	if (pid > 0 && waitpid(pid, &pure_status, 0) != pid)
		pure_status = -1;
	host_pure_status = port_test_host_pure_virtual_status();
	LINUX_CHECK(l_pure_virtual, (pure_status & 0x7f) == 6 && pure_status == host_pure_status);
}

/* the 64-bit quotients, rounded toward zero, against the host's */
static void t_divide(void)
{
	static volatile long long dividends[] = { -7, 7, 0x7fffffffffffffffLL, -0x7fffffffffffffffLL, 1000000000000LL,
		-5, 0, 0x100000000LL };
	static volatile long long divisors[] = { 3, -3, 7, 0x100000001LL, -1000, 0x7fffffffffffffffLL, 1, -1 };
	static volatile unsigned long long udividends[] = { 7, 0xffffffffffffffffULL, 0x8000000000000000ULL,
		0x100000000ULL, 123456789012345ULL, 0 };
	static volatile unsigned long long udivisors[] = { 3, 1, 0xffffffffULL, 0x100000000ULL, 0xfffffffffffffffeULL,
		10 };
	long long q = 0;
	unsigned long long u = 0;
	for (unsigned i = 0; i < sizeof(dividends) / sizeof(dividends[0]); i++)
		for (unsigned j = 0; j < sizeof(divisors) / sizeof(divisors[0]); j++) {
			long long x = dividends[i], y = divisors[j];
			LINUX_CALL(l_divdi3, q = x / y);
			LINUX_CHECK(l_divdi3, q == port_test_host_divdi3(x, y));
		}
	long long x = dividends[0], y = divisors[0];
	LINUX_CALL(l_divdi3, q = x / y);
	LINUX_CHECK(l_divdi3, q == -2);
	y = divisors[1];
	LINUX_CALL(l_divdi3, q = x / y);
	LINUX_CHECK(l_divdi3, q == 2);
	for (unsigned i = 0; i < sizeof(udividends) / sizeof(udividends[0]); i++)
		for (unsigned j = 0; j < sizeof(udivisors) / sizeof(udivisors[0]); j++) {
			unsigned long long x = udividends[i], y = udivisors[j];
			LINUX_CALL(l_udivdi3, u = x / y);
			LINUX_CHECK(l_udivdi3, u == port_test_host_udivdi3(x, y));
		}
	unsigned long long ux = udividends[1], uy = udivisors[0];
	LINUX_CALL(l_udivdi3, u = ux / uy);
	LINUX_CHECK(l_udivdi3, u == 0x5555555555555555ULL);
	/* each from a stack 4 bytes off a 16-byte boundary: two 8-byte arguments */
	union { long long q[2]; unsigned long long u[2]; unsigned long words[4]; } arguments;
	long long (__cdecl *divide)(long long, long long) = __divdi3;
	arguments.q[0] = dividends[0];
	arguments.q[1] = divisors[0];
	LINUX_CALL(l_divdi3, q = (long long)off_boundary_call((unsigned long)divide, arguments.words, 0));
	LINUX_CHECK(l_divdi3, q == -2);
	unsigned long long (__cdecl *udivide)(unsigned long long, unsigned long long) = __udivdi3;
	arguments.u[0] = udividends[1];
	arguments.u[1] = udivisors[0];
	LINUX_CALL(l_udivdi3, u = off_boundary_call((unsigned long)udivide, arguments.words, 0));
	LINUX_CHECK(l_udivdi3, u == 0x5555555555555555ULL);
}

static void t_linux_names(void)
{
	t_floorf();
	t_new_delete();
	t_guard();
	t_pure_virtual();
	t_divide();
	/* the two static objects above registered their destructors before main */
	linux_calls[l_cxa_atexit] = 2;
	LINUX_CHECK(l_cxa_atexit, first_static.name[0] == 'f' && second_static.name[0] == 's');
	for (int n = 0; n < l_count; n++) {
		char detail[96];
#if !defined(__clang__)
		if (n == l_floorf)
			continue;       /* not this compiler's call (t_floorf) */
#endif
		bool counted = n == l_pure_virtual ? linux_calls[n] == 0 : linux_calls[n] > 0;
		if (linux_bad_line[n])
			snprintf(detail, sizeof(detail), "against the host's: line %d differs", linux_bad_line[n]);
		else if (n == l_pure_virtual)
			snprintf(detail, sizeof(detail), "the child ended as the host's: status %d and %d", pure_status,
				host_pure_status);
		else if (n == l_cxa_atexit)
			snprintf(detail, sizeof(detail), "registered before main; see the lines after the run");
		else if (n == l_guard_acquire || n == l_guard_release)
			snprintf(detail, sizeof(detail), "the initialiser ran once in two calls");
		else
			snprintf(detail, sizeof(detail), "the host's results");
		report(linux_names[n], linux_calls[n], counted && !linux_bad_line[n], !linux_sp_differs[n], detail);
	}
}
#endif

static void t_host_names(void)
{
	t_asin();
	t_atoi();
	t_calloc_free();
	t_strchr();
	t_strcpy();
	t_strncmp();
	t_launch_file();
	t_debug_files();
	t_print();
	for (int n = 0; n < n_count; n++) {
		char detail[64];
		if (host_bad_line[n])
			snprintf(detail, sizeof(detail), "against the host's: line %d differs", host_bad_line[n]);
		else
			snprintf(detail, sizeof(detail), "the host's results");
		report(host_names[n], host_calls[n], host_calls[n] > 0 && !host_bad_line[n], !host_sp_differs[n], detail);
	}
}

static void (*const tests[])(void) = {
	t_memset, t_memcpy, t_memmove, t_memcmp, t_strcmp, t_strlen, t_strncpy, t_strrchr, t_strspn, t_strpbrk,
	t_strstr,
	t_sqrt, t_sin, t_cos, t_tan, t_acos, t_atan, t_exp, t_exp2, t_log, t_log10, t_floor, t_ceil, t_atan2, t_pow,
	t_fmod, t_time, t_atexit,
#if defined(PORT_TEST_LINUX_NAMES)
	t_linux_names,
#endif
	t_host_names,
};

extern "C" unsigned long port_count_calls[] __attribute__((weak));

extern "C" int __cdecl port_test_main(int argc, char **argv) __asm__("main");
extern "C" int __cdecl port_test_main(int argc, char **argv)
{
	(void)argc;
	(void)argv;
	for (unsigned i = 0; i < sizeof(tests) / sizeof(tests[0]); i++)
		tests[i]();
	say("done\n");
	if (getenv("PORT_TEST_LINGER"))
		usleep(700000);         /* the counters' last values read meanwhile */
	return 0;
}
"""

# The host library's own functions for the runtime check's comparisons,
# called by their plain names from host code (built as the port's C files
# are): the reference each port_game_ definition no run reaches is held
# to. The print and scan calls are the host's own variadic calls with the
# arguments given, not an argument list handed on.
RUNTIME_HOST = r"""
/* generated by port/link/link_test.py */
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
double port_test_host_asin(double x) { return asin(x); }
int port_test_host_atoi(const char *text) { return atoi(text); }
void *port_test_host_calloc(size_t count, size_t size) { return calloc(count, size); }
void port_test_host_free(void *address) { free(address); }
FILE *port_test_host_fopen(const char *name, const char *mode) { return fopen(name, mode); }
int port_test_host_fclose(FILE *file) { return fclose(file); }
int port_test_host_fflush(FILE *file) { return fflush(file); }
char *port_test_host_fgets(char *text, int count, FILE *file) { return fgets(text, count, file); }
size_t port_test_host_fread(void *data, size_t size, size_t count, FILE *file)
{
	return fread(data, size, count, file);
}
size_t port_test_host_fwrite(const void *data, size_t size, size_t count, FILE *file)
{
	return fwrite(data, size, count, file);
}
int port_test_host_fseek(FILE *file, long offset, int origin) { return fseek(file, offset, origin); }
long port_test_host_ftell(FILE *file) { return ftell(file); }
int port_test_host_fscanf_none(FILE *file, const char *format) { return fscanf(file, format); }
int port_test_host_fscanf_long(FILE *file, const char *format, long *value) { return fscanf(file, format, value); }
int port_test_host_printf_text(const char *format, const char *text) { return printf(format, text); }
int port_test_host_sprintf_byte(char *buffer, const char *format, int byte, int separator)
{
	return sprintf(buffer, format, byte, separator);
}
int port_test_host_sprintf_width(char *buffer, const char *format, int width, const char *text)
{
	return sprintf(buffer, format, width, text);
}
int port_test_host_vsprintf(char *buffer, const char *format, va_list arguments)
{
	return vsprintf(buffer, format, arguments);
}
char *port_test_host_strchr(const char *text, int character) { return strchr(text, character); }
char *port_test_host_strcpy(char *destination, const char *source) { return strcpy(destination, source); }
int port_test_host_strncmp(const char *a, const char *b, size_t count) { return strncmp(a, b, count); }
#if defined(PORT_GAME_RUNTIME_LINUX_NAMES)
/* a Linux-named build's own names: the host's floorf, its nothrow operator
   new and new[] (null on failure), its operator delete and delete[], the
   host compiler's own 64-bit division, and a child that reaches the
   host's __cxa_pure_virtual, whose end status is returned */
float port_test_host_floorf(float x) { return floorf(x); }
float port_test_host_floor_float(float x) { return (float)floor((double)x); }
extern const char port_test_host_nothrow __asm__("_ZSt7nothrow");
void *port_test_host_nothrow_new(size_t size, const void *nothrow) __asm__("_ZnwjRKSt9nothrow_t");
void *port_test_host_nothrow_new_array(size_t size, const void *nothrow) __asm__("_ZnajRKSt9nothrow_t");
void port_test_host_plain_delete(void *block) __asm__("_ZdlPv");
void port_test_host_plain_delete_array(void *block) __asm__("_ZdaPv");
void *port_test_host_new(size_t size) { return port_test_host_nothrow_new(size, &port_test_host_nothrow); }
void *port_test_host_new_array(size_t size) { return port_test_host_nothrow_new_array(size, &port_test_host_nothrow); }
void port_test_host_delete(void *block) { port_test_host_plain_delete(block); }
void port_test_host_delete_array(void *block) { port_test_host_plain_delete_array(block); }
long long port_test_host_divdi3(long long dividend, long long divisor) { return dividend / divisor; }
unsigned long long port_test_host_udivdi3(unsigned long long dividend, unsigned long long divisor)
{
	return dividend / divisor;
}
void __cxa_pure_virtual(void);
int fork(void);
int waitpid(int pid, int *status, int options);
void _exit(int status);
int setrlimit(int resource, const void *limit);
int port_test_host_pure_virtual_status(void)
{
	int status = -1, pid = fork();
	if (pid == 0) {
		static const unsigned long no_core[2] = { 0, 0 };
		setrlimit(4, no_core);  /* RLIMIT_CORE */
		__cxa_pure_virtual();
		_exit(0);
	}
	if (pid < 0 || waitpid(pid, &status, 0) != pid)
		return -1;
	return status;
}
#endif
"""

# Variables shorter than what is read or written through their address, and
# the same variables at the right size (port/link/reach.py): the functions
# that reach too far are in another file, as the game's are.
REACH_SOURCES = {
    "caller": r"""
// generated by port/link/link_test.py
struct s_port_test_place { int cell; short cluster; short map; };
void port_test_place_set(s_port_test_place *place);
bool port_test_range(float *values);
void port_test_at(int *values, int index);
int port_test_head;
static short port_test_own[3];
s_port_test_place port_test_whole;
int port_test_short_place(void)
{
	struct { unsigned char bytes[4]; short value; } result;
	port_test_place_set((s_port_test_place *)&result);
	return result.value;
}
int port_test_right_place(void)
{
	s_port_test_place result;
	port_test_place_set(&result);
	return result.cluster;
}
float port_test_short_range(void)
{
	float values[2];
	port_test_range(values);
	return values[0];
}
float port_test_right_tail(void)
{
	float values[6];
	port_test_range(values + 3);
	return values[4];
}
float port_test_short_tail(void)
{
	float values[5];
	port_test_range(values + 3);
	return values[4];
}
int port_test_run_time(int index)
{
	int values[2];
	port_test_at(values, index);
	return values[0];
}
short port_test_globals(void)
{
	port_test_place_set((s_port_test_place *)&port_test_head);
	port_test_place_set((s_port_test_place *)port_test_own);
	port_test_place_set(&port_test_whole);
	return port_test_own[1];
}
// three pointers to a larger type: the first two are only ever read, so what is
// reached through them is the array's; the third is set again in the other file
struct s_port_test_box { float low[3]; float high[3]; };
float port_test_flat[4];
float port_test_full[6];
float port_test_spare[4];
s_port_test_box *port_test_steady = (s_port_test_box *)port_test_flat;
s_port_test_box *port_test_steady_full = (s_port_test_box *)port_test_full;
s_port_test_box *port_test_changing = (s_port_test_box *)port_test_spare;
""",
    "callee": r"""
// generated by port/link/link_test.py
struct s_port_test_place { int cell; short cluster; short map; };
static void port_test_rest(s_port_test_place *place)
{
	place->cluster = 2;
	place->map = 3;
}
void port_test_place_set(s_port_test_place *place)
{
	place->cell = 1;
	port_test_rest(place);
}
bool port_test_range(float *values)
{
	for (int i = 0; i < 3; i++)
		values[i] = (float)i;
	return true;
}
void port_test_at(int *values, int index)
{
	values[index] = 1;
}
struct s_port_test_box { float low[3]; float high[3]; };
extern s_port_test_box *port_test_steady;
extern s_port_test_box *port_test_steady_full;
extern s_port_test_box *port_test_changing;
float port_test_box_flat(void)
{
	s_port_test_box box = *port_test_steady;
	return box.high[2];
}
float port_test_box_full(void)
{
	s_port_test_box box = *port_test_steady_full;
	return box.high[2];
}
float port_test_box_changing(s_port_test_box *other)
{
	port_test_changing = other;
	return port_test_changing->high[2];
}
"""}
REACH_EXPECTED = {
    ("local", "write", "port_test_short_place", "result", 6, 8),
    ("local", "write", "port_test_short_range", "values", 8, 12),
    ("local", "write", "port_test_short_tail", "values", 20, 24),
    ("global", "write", "port_test_globals", "port_test_head", 4, 8),
    ("global", "write", "port_test_globals", "port_test_own", 6, 8),
    ("global", "read", "port_test_box_flat", "port_test_flat", 16, 24),
}

# Loops only another thread, or nothing, can end, and two that end by
# themselves (port/link/loops.py).
LOOPS_SOURCE = r"""
// generated by port/link/link_test.py
struct s_port_test_wait { int buffer; bool done; bool asked; };
struct s_port_test_link { s_port_test_link *next; int value; };
s_port_test_wait port_test_wait;
bool port_test_work(void);
void port_test_waits(void)
{
	while (port_test_wait.buffer)
	{
		port_test_wait.asked = true;
		if (port_test_wait.done)
			port_test_work();
	}
}
void port_test_bare_wait(void)
{
	while (!port_test_wait.done)
		;
}
void port_test_endless(int leave)
{
	if (!leave)
	{
		port_test_work();
		for (;;)
			;
	}
}
s_port_test_link *port_test_last(s_port_test_link *link)
{
	while (link->next)
		link = link->next;
	return link;
}
int port_test_sum(int const *values, int count)
{
	int sum = 0;
	for (int i = 0; i < count; i++)
		sum += values[i];
	return sum;
}
"""

MEMBERS_REPLACEMENT = r"""
// generated by port/link/link_test.py: the hand-built object's place taken
// by one whose entries take the host's member call, as port/link/member_tables.cpp does
#define PORT_LINK_REPLACES(name) \
	extern "C" { extern const char port_link_replaces_##name; const char port_link_replaces_##name = 1; }
struct port_test_callbacks
{
	long (__stdcall *add)(long);
	long (__stdcall *mul)(long, long);
};
extern const port_test_callbacks port_test_callbacks_table;
static long __cdecl port_test_forward_add(void *object, long a)
{
	(void)object;
	return port_test_callbacks_table.add(a);
}
static long __cdecl port_test_forward_mul(void *object, long a, long b)
{
	(void)object;
	return port_test_callbacks_table.mul(a, b);
}
static const void *const port_test_forward_table[2] =
{
	(const void *)port_test_forward_add,
	(const void *)port_test_forward_mul,
};
PORT_LINK_REPLACES(port_test_hand_object)
const void *port_test_hand_object = (const void *)port_test_forward_table;
"""
MEMBERS_PORT = r"""
/* generated by port/link/link_test.py: a class implemented in C under its
   Microsoft names, with Microsoft's member call, as port/library/pages.c is */
struct port_test_object { const void *const *methods; long value; };
struct port_test_object *__thiscall port_test_construct(struct port_test_object *self, long a)
	__asm__("??0port_test_library@@QAE@J@Z");
struct port_test_object *__thiscall port_test_construct(struct port_test_object *self, long a)
{
	self->value = a;
	return self;
}
static long __thiscall port_test_slot0(struct port_test_object *self) { return self->value; }
static long __thiscall port_test_slot1(struct port_test_object *self, long a) { return self->value + a; }
static long __thiscall port_test_slot2(struct port_test_object *self, long a, long b) { return self->value * a + b; }
const void *const port_test_table[3] __asm__("??_7port_test_view@@6B@") =
	{ (const void *)port_test_slot0, (const void *)port_test_slot1, (const void *)port_test_slot2 };
const void *const port_test_counted_table[2] __asm__("??_7port_test_counted@@6B@") =
	{ (const void *)port_test_slot0, (const void *)port_test_slot0 };
long __thiscall port_test_scale(void *device, long b) __asm__("?scale@port_test_device@@QAEJJ@Z");
long __thiscall port_test_scale(void *device, long b) { return *(long *)device * b; }
long port_test_count __asm__("?count@port_test_device@@2JA") = 3;
"""

# the stand-ins (--stand-in): a game file that defines a made-up record's
# pointer, as a game file defines a global a stand-in fills, and reports it
# when the game's main runs; linked with a made-up stand-ins file of
# port/link/stand_ins.cpp's form (STANDIN_FILE: the tree's offers none)
# and port/link/start.cpp
STANDIN_SOURCE = r"""
// generated by port/link/link_test.py
#include <stdio.h>
struct port_test_record
{
	unsigned char unknown00[8];
	char *data;
	long size;
	unsigned char active;
};
port_test_record *port_test_scratch;
void program_run()
{
	if (!port_test_scratch)
		printf("port test: record null\n");
	else
		printf("port test: record set, data %s, size %ld, active %d\n", port_test_scratch->data ? "set" : "null",
			port_test_scratch->size, (int)port_test_scratch->active);
	fflush(0);
}
"""
# its stand-in, one block of the stand-ins file's form, which link.py turns
# on with its macro (STAND_IN_PREFIX and the name)
STANDIN_NAME = "port_test_scratch"
STANDIN_FILE = r"""
// generated by port/link/link_test.py: a stand-ins file of port/link/stand_ins.cpp's form
#include <stdio.h>

#ifdef PORT_LINK_STAND_IN_port_test_scratch

struct port_test_record;
extern port_test_record *port_test_scratch;

static union
{
	unsigned char bytes[0x40];
	long align;
} port_test_scratch_block;

struct port_test_stand_in
{
	port_test_stand_in()
	{
		if (!port_test_scratch)
		{
			port_test_scratch = (port_test_record *)&port_test_scratch_block;
			printf("port link: stand-in: port_test_scratch points at a zero-filled record of %u bytes\n",
				(unsigned)sizeof(port_test_scratch_block));
		}
		else
		{
			printf("port link: stand-in: port_test_scratch already set, left as it is\n");
		}
		fflush(0);
	}
};

static port_test_stand_in port_test_stand_in_now;

#endif
"""

# the file trace (port/link.py --trace-files): a host program that opens
# files by host path, as the port's runtime does: a file on d: twice, a
# file that is not there, and a file it writes on z:
FILES_SOURCE = r"""
/* generated by port/link/link_test.py */
#include <fcntl.h>
#include <unistd.h>
int main(int argc, char **argv)
{
	int fd;
	if (argc < 4)
		return 2;
	fd = open(argv[1], O_RDONLY);
	if (fd >= 0)
		close(fd);
	fd = open(argv[1], O_RDONLY);
	if (fd >= 0)
		close(fd);
	fd = open(argv[2], O_RDONLY);
	if (fd >= 0)
		close(fd);
	fd = open(argv[3], O_WRONLY | O_CREAT | O_TRUNC, 0666);
	if (fd >= 0)
	{
		if (write(fd, "x", 1) != 1)
			return 3;
		close(fd);
	}
	return 0;
}
"""

PROGRESS_SOURCE = r"""
/* generated by port/link/link_test.py: counts in the graphics device's
   state record as the device does, 20 ms a frame, a draw call from frame 10,
   then waits 0.3 s before it ends */
#define _POSIX_C_SOURCE 199309L
#include <time.h>
#include "graphics.h"
struct port_graphics_state port_graphics;
int main(void)
{
	struct timespec step = { 0, 20000000 };
	int i;
	for (i = 0; i < 60; i++)
	{
		port_graphics.swaps++;
		if (i == 10)
			port_graphics.draws = 7;
		nanosleep(&step, 0);
	}
	/* the reader reads every 0.1 s: the last counts stay for it */
	step.tv_nsec = 300000000;
	nanosleep(&step, 0);
	return 0;
}
"""

# the scripted gamepad (port/link/pad.c) with a stand-in for the runtime's
# gamepad calls: each state change written with its time, then 1.5 s for
# the script to finish
PAD_SOURCE = r"""
/* generated by port/link/link_test.py */
#define _POSIX_C_SOURCE 199309L
#include <stdio.h>
#include <time.h>
static struct timespec pad_test_start;
static double pad_test_now(void)
{
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return (double)(t.tv_sec - pad_test_start.tv_sec) + (double)(t.tv_nsec - pad_test_start.tv_nsec) / 1e9;
}
int port_gamepad_claim(void)
{
	return 2;
}
void port_gamepad_set_state(int port, unsigned short buttons, const unsigned char analog[8],
	short left_x, short left_y, short right_x, short right_y)
{
	int i, a = -1;
	for (i = 0; i < 8; i++)
		if (analog[i])
			a = i;
	printf("state %d %#x %d %d %.2f\n", port, buttons, a, left_x | left_y | right_x | right_y, pad_test_now());
	fflush(stdout);
}
int main(void)
{
	struct timespec wait = { 1, 500000000 };
	clock_gettime(CLOCK_MONOTONIC, &pad_test_start);
	nanosleep(&wait, 0);
	return 0;
}
"""

CALL_ORDER = ["port_test_c", "port_test_std", "port_test_fast", "port_test_cpp_std",
              "port_test_cpp_fast", "port_test_cpp_float", "member", "std_member", "fast_member",
              "port_test_wide", "port_test_small", "port_test_make", "port_test_cpp_make",
              "port_test_reg_make"]
# the exit status of a run that goes through: the first call that moved the
# stack pointer (its place in CALL_ORDER, from 1), or this for a stand-in
# object that is missing, shared or not zero
FAKE_STATUS = 15
# every run's exit status when two classes' functions of one name were linked as one
SAME_STATUS = 16


SETTINGS_CHILD = """
# generated by port/link/link_test.py: what a check's programs get when the caller has every setting of the port's set
import importlib.util, json, os, sys
from pathlib import Path
spec = importlib.util.spec_from_file_location("link_test", sys.argv[1])
test = importlib.util.module_from_spec(spec)
spec.loader.exec_module(test)
test.test_settings.own(sys.argv[2])
link = test.load_link()
script, program, players = Path(sys.argv[3]), sys.argv[4], sys.argv[5]


def refused(words, environment):
    # whether the rule refuses a start, before the program runs
    try:
        return "started, exit %d" % test.subprocess.run(words, env=environment, stdout=test.subprocess.DEVNULL).returncode
    except test.test_settings.NoRoot:
        return "refused"


root, no_root = {"HALO2_PORT_ROOT": sys.argv[2]}, {"PATH": os.environ["PATH"]}
starts = {
    "no root": refused([program], no_root), "an empty root": refused([program], {"HALO2_PORT_ROOT": ""}),
    "the player's root": refused([program], {"HALO2_PORT_ROOT": players}),
    "the player's root, for Wine": refused([program], {"HALO2_PORT_ROOT": "Z:" + players.replace("/", chr(92))}),
    "no root, by another program": refused(["env", program], no_root),
    "its own": refused([program], root), "this script's": refused([program], None),
    "its own, for Wine": refused([program], {"HALO2_PORT_ROOT": "Z:" + sys.argv[2].replace("/", chr(92))}),
    "fresh()": refused([program], test.test_settings.fresh()),
    "a tool with no root": refused(["true"], no_root)}
print(json.dumps({"starts": starts, "run": link.run([str(script)]).stdout,
                  "run_image": link.run_image(script, script.parent, 20)[1],
                  "os.environ": "".join("%s=%s\\n" % kv for kv in os.environ.items())}))
"""


def check_settings(link, out):
    """port/test_settings.py: this script's start with every setting that
    names a drive, a root or a file set to a folder that is not its own.
    No program the checks start by port/link.py's two ways,
    or by a copy of this script's environment, gets one of them; each gets
    the script's own root. And a program of the build folder started with
    no root, or with one that is the player's, is refused, the others are
    not. The number of failures (0 or 1)."""
    sdir = out / "settings"
    shutil.rmtree(sdir, ignore_errors=True)
    sdir.mkdir(parents=True)
    child, script = sdir / "child.py", sdir / "said.sh"
    child.write_text(SETTINGS_CHILD)
    script.write_text("#!/bin/sh\nexec env\n")
    script.chmod(0o755)
    program = sdir / "a program"
    shutil.copy(shutil.which("true"), program)
    players = str(sdir / "of the player")
    given = dict(("HALO2_PORT_DRIVE_%c" % c, players) for c in "ABCDEFGHIJKLMNOPQRSTUVWXYZ")
    given.update((n, players) for n in ("HALO2_PORT_ROOT", "HALO2_PORT_XBE", "HALO2_PORT_INPUT_DIR",
                                        "HALO2_PORT_GAMEPAD_SCRIPT", "PORT_ONLINE_ADDRESS") +
                 test_settings.OTHER_SETTINGS)
    q = subprocess.run([sys.executable, str(child), str(Path(__file__).resolve()), str(sdir / "root"), str(script),
                        str(program), str(Path.home() / ".local" / "share" / "halo2-port")],
                       capture_output=True, text=True, env=dict(os.environ, **given), cwd=str(ROOT), timeout=60)
    try:
        said = json.loads(q.stdout.splitlines()[-1])
    except (ValueError, IndexError):
        print("FAIL settings: the start says %r %s" % (q.stdout[-200:], q.stderr[-400:]))
        return 1
    starts = said.pop("starts")
    wrong = ["a start with %s is %s" % (case, how) for case, how in starts.items()
             if how != ("refused" if case.startswith(("no root", "an empty", "the player's")) else "started, exit 0")]
    for how, text in sorted(said.items()):
        lines = text.splitlines()
        wrong += ["%s: %s" % (how, l) for l in lines if players in l]
        if "HALO2_PORT_ROOT=%s" % (sdir / "root") not in lines:
            wrong.append("%s: no root of the script's own" % how)
    if wrong:
        print("FAIL settings: %d faults: %s" % (
            len(wrong), "; ".join(wrong)[:600]))
        return 1
    print("ok   settings: with %d of the port's settings naming another folder at the start, no program of the checks "
          "gets one (%s); each has the script's own root; %d starts with no root or the player's are refused, %d with "
          "the script's own or of a tool are not" % (
              len(given), ", ".join(sorted(said)), sum(v == "refused" for v in starts.values()),
              sum(v != "refused" for v in starts.values())))
    return 0


def check_network(link):
    """Whether a run is on the network (off_the_network): one with no window is not, unless a setting of the network's is
    given; a game in a window is. The number of failures (0 or 1)."""
    off, wrong = {"PORT_ONLINE_ADDRESS": "off"}, []
    for env, want in (({}, off), ({"HALO2_PORT_WINDOW": ""}, off), ({"HALO2_PORT_WINDOW": "0"}, off), ({"HALO2_PORT_WINDOW_SCALE": "2"}, off),
                      ({"HALO2_PORT_WINDOW": "1"}, {}), ({"PORT_ONLINE_ADDRESS": "127.0.0.1"}, {}), ({"PORT_ONLINE_PORT_BASE": "47300"}, {}),
                      ({"HALO2_PORT_WINDOW": "1", "PORT_ONLINE_ADDRESS": "off"}, {})):
        got = link.off_the_network(env)
        if got != want:
            wrong.append("%s: %s" % (env, got))
    if wrong:
        print("FAIL network: %s" % "; ".join(wrong))
        return 1
    print("ok   network: a run with no window is off the network unless it is told of one; a game in a window is on it")
    return 0


def load_link():
    spec = importlib.util.spec_from_file_location("port_link", ROOT / "port" / "link.py")
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def check_exit(link, compile_cmd, out, drv, rename):
    """The end of a run: the game's main exits with EXIT_STATUS after
    registering an exit-time function; linked with port/link/start.cpp the
    status stays, that function runs and the static object's destructor
    does not; linked with a plain main the destructor runs (the control).
    The number of failures (0 or 1)."""
    def rel(p):
        return os.path.relpath(p, ROOT)
    cmd = list(compile_cmd) + ["-DPORT_TEST_EXIT_STATUS=%d" % EXIT_STATUS]
    (out / "exit-game.cpp").write_text(EXIT_SOURCE)
    (out / "exit-plain-main.cpp").write_text(EXIT_PLAIN_MAIN)
    sources = (("game", out / "exit-game.cpp"), ("plain", out / "exit-plain-main.cpp"),
               ("start", ROOT / "port" / "link" / "start.cpp"))
    objs = {}
    for key, src in sources:
        obj = out / ("exit-%s.o" % key)
        q = link.run(cmd + ["-c", "-o", rel(obj), rel(src)])
        if q.returncode != 0:
            print("FAIL exit: %s does not compile: %s" % (rel(src), q.stderr[-500:]))
            return 1
        objs[key] = obj
    got = {}
    for mode, parts in (("start", ("start", "game")), ("plain", ("plain", "game"))):
        objects = [objs[p] for p in parts]
        if rename:
            keys = [rel(o) for o in objects]
            tables = dict((k, link.read_symbols(ROOT / k)) for k in keys)
            names, _ = link.link_name_map(tables)
            if names:
                objects, _ = link.rename_objects(objects, keys, tables, names, out / ("exit-objects-" + mode), 1)
        image = out / ("exit-%s.elf" % mode)
        q = link.run(drv + ["-no-pie", "-o", rel(image)] + [rel(o) for o in objects])
        if q.returncode != 0 or not image.exists():
            print("FAIL exit: the %s link failed: %s" % (mode, q.stderr[-500:]))
            return 1
        r = subprocess.run([str(image)], capture_output=True, timeout=30, stdin=subprocess.DEVNULL)
        err = r.stderr.decode("latin-1")
        got[mode] = (r.returncode, "later ran" in err, "destructor ran" in err)
    if got["plain"][2] is not True:
        print("FAIL exit: the control (a plain main) ran no static destructor %s, so the check shows nothing" % (
            got["plain"],))
        return 1
    if got["start"] != (EXIT_STATUS, True, False):
        print("FAIL exit: with port/link/start.cpp: exit %s, the later exit-time function %s, the static "
              "destructor %s (expected exit %d, ran, did not run)" % (
                  got["start"][0], "ran" if got["start"][1] else "did not run",
                  "ran" if got["start"][2] else "did not run", EXIT_STATUS))
        return 1
    print("ok   exit: with port/link/start.cpp the run ends with exit %d, the exit-time function registered "
          "after main started runs (as the runtime's own, which stops the gamepad's motors, is), and the "
          "static object's destructor does not run (a plain main runs it)" % EXIT_STATUS)
    return 0


def check_link_killed(link, out):
    """A run without a window ends when link.py is killed: a program that
    starts a waiting one as link.py starts a game is killed, and the waiting
    one has to be gone at once, by the signal of the time limit. In a game
    with a window it stays (the control; the check ends it). The number of
    failures (0 or 1)."""
    starter = out / "killed-starter.py"
    starter.write_text("import importlib.util, os, sys, time\n"
                       "spec = importlib.util.spec_from_file_location('port_link_killed', sys.argv[1])\n"
                       "link = importlib.util.module_from_spec(spec)\n"
                       "spec.loader.exec_module(link)\n"
                       "proc = link.started_image(['/bin/sleep', '60'], '.', {'HALO2_PORT_WINDOW': sys.argv[2]})\n"
                       "print(proc.pid, flush=True)\n"
                       "time.sleep(60)\n")

    def there(pid):
        try:
            return (Path("/proc") / pid / "stat").read_text().rsplit(")", 1)[1].split()[0] != "Z"
        except OSError:
            return False
    got = {}
    for window in ("", "1"):
        p = subprocess.Popen([sys.executable, "-B", str(starter), str(ROOT / "port" / "link.py"), window], cwd=str(ROOT),
                             stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, text=True)
        pid = p.stdout.readline().strip()
        began = pid.isdigit() and there(pid)
        p.kill()
        p.wait()
        until = time.monotonic() + (10 if not window else 1)
        while began and there(pid) and time.monotonic() < until:
            time.sleep(0.05)
        got[window] = (began, began and there(pid))
        if got[window][1]:
            os.kill(int(pid), signal.SIGKILL)
        p.stdout.close()
    if got != {"": (True, False), "1": (True, True)}:
        print("FAIL killed: (started, still there after link.py was killed) without a window %s, with one %s; expected "
              "(True, False) and (True, True)" % (got[""], got["1"]))
        return 1
    print("ok   killed: when link.py is killed, a run without a window ends with it; a game in a window goes on")
    return 0


def check_time_end(link, compile_cmd, out, drv, asm, compiler, rename):
    """The end of a run at the time limit (port/link/time_limit.c): a game
    file whose main registers an exit-time function and then spins, or
    waits in a system call, linked with port/link/start.cpp, the stand-ins'
    handler (port/link.py's standins_text) and time_limit.c built as
    port/link.py builds the port's C files, run through port/link.py's
    run_image with a 2 s limit: the handler reports the time limit's signal,
    then the run ends itself through exit with TIME_STATUS within
    TIME_GRACE seconds, the exit-time function runs and the static object's
    destructor does not. The control, the same link without time_limit.c,
    ends at the handler with STOP_EXIT and runs neither. A link with a
    graphics backend's end (TIMEEND_GRAPHICS) runs that once and before the
    exit-time function. The number of failures (0 or 1)."""
    def rel(p):
        return os.path.relpath(p, ROOT)
    tdir = out / "timeend"
    if tdir.exists():
        shutil.rmtree(tdir)
    tdir.mkdir(parents=True)
    game = tdir / "timeend-game.cpp"
    game.write_text(TIMEEND_SOURCE)
    objs = {}
    for key, src in (("game", game), ("start", ROOT / "port" / "link" / "start.cpp")):
        obj = tdir / ("timeend-%s.o" % key)
        q = link.run(list(compile_cmd) + ["-c", "-o", rel(obj), rel(src)])
        if q.returncode != 0:
            print("FAIL timeend: %s does not compile: %s" % (rel(src), q.stderr[-500:]))
            return 1
        objs[key] = obj
    pcmd = link.folder_c_command("port/link") or (
        (["gcc", "-m32"] if compiler == "gcc" else ["clang", "--target=i686-linux-gnu"]) + link.PORT_C_FLAGS)
    tobj = tdir / "time_limit.o"
    q = link.run(pcmd + ["-c", "-o", rel(tobj), "port/link/time_limit.c"])
    if q.returncode != 0:
        print("FAIL timeend: port/link/time_limit.c does not compile: %s" % q.stderr[-500:])
        return 1
    gfile, gobj = tdir / "graphics-end.c", tdir / "graphics-end.o"
    gfile.write_text(TIMEEND_GRAPHICS)
    q = link.run(pcmd + ["-c", "-o", rel(gobj), rel(gfile)])
    if q.returncode != 0:
        print("FAIL timeend: the graphics end's stand-in does not compile: %s" % q.stderr[-500:])
        return 1
    sfile, sobj = tdir / "stand-ins.s", tdir / "stand-ins.o"
    sfile.write_text(link.standins_text([]))
    q = link.run(asm + ["-c", "-o", rel(sobj), rel(sfile)])
    if q.returncode != 0:
        print("FAIL timeend: the stand-ins do not assemble: %s" % q.stderr[-500:])
        return 1
    objects = [objs["start"], objs["game"]]
    if rename:
        keys = [rel(o) for o in objects]
        tables = dict((k, link.read_symbols(ROOT / k)) for k in keys)
        names, _ = link.link_name_map(tables)
        if names:
            objects, _ = link.rename_objects(objects, keys, tables, names, tdir / "objects", 1)
    got, said_lines = {}, {}
    for mode, extra in (("end", [tobj]), ("graphics", [tobj, gobj]), ("control", [])):
        image = tdir / ("timeend-%s.elf" % mode)
        q = link.run(drv + ["-no-pie", "-o", rel(image), rel(sobj)] + [rel(o) for o in objects] +
                     [rel(o) for o in extra])
        if q.returncode != 0 or not image.exists():
            print("FAIL timeend: the %s link failed: %s" % (mode, q.stderr[-500:]))
            return 1
        hows = (("spin", {}), ("wait", {"PORT_TEST_TIME_WAIT": "1"})) + \
            ((("interrupt", {}),) if mode == "end" and hasattr(link, "run_children") else ())
        for how, env in hows:
            if mode != "end" and how == "wait":
                continue
            ended = {}
            if how == "interrupt":
                status, outs, err, took = interrupted_run(link, image, tdir, ended, INTERRUPT_AFTER, INTERRUPT_LIMIT)
                if err is None:
                    print("FAIL timeend: Ctrl+C %.1f s into a run went past port/link.py's run_image "
                          "(the run is killed)" % INTERRUPT_AFTER)
                    return 1
                interrupt = (ended.get("interrupted"), took)
            else:
                status, outs, err = link.run_image(image, tdir, 2, env=env, ended=ended)
            f = link.FAULT_RE.search(err)
            said_lines[(mode, how)] = re.findall(r"port test: (graphics ended|later ran)", err)
            got[(mode, how)] = (status, int(f.group(1), 16) if f else None, ended.get("status"),
                                ended.get("killed"), "ready" in err, "later ran" in err,
                                "destructor ran" in err, bool(link.TIME_LINE_RE.search(err)),
                                ended.get("seconds"), link.time_end_note(ended, err))
    want_end = (None, link.TIME_SIGNAL, link.TIME_STATUS, False, True, True, False, True)
    want_control = (None, link.TIME_SIGNAL, link.STOP_EXIT, False, True, False, False, False)
    fields = ("status at the limit", "signal reported", "exit after it", "killed", "ready", "the exit-time "
              "function ran", "the destructor ran", "the thread's line")
    for key, want in ((("end", "spin"), want_end), (("end", "wait"), want_end), (("graphics", "spin"), want_end),
                      (("control", "spin"), want_control), (("end", "interrupt"), want_end)):
        if key not in got:
            continue
        if got[key][:8] != want:
            print("FAIL timeend: %s (%s): %s (expected %s)" % (
                key[0], key[1], ", ".join("%s %s" % (n, g) for n, g in zip(fields, got[key])),
                ", ".join("%s %s" % (n, w) for n, w in zip(fields, want))))
            return 1
    order = said_lines[("graphics", "spin")]
    if order != ["graphics ended", "later ran"] or "graphics ended" in said_lines[("end", "spin")]:
        print("FAIL timeend: with a graphics backend's end in the link the run said %s, without one %s (expected the "
              "graphics' end once and then the exit-time function, and no graphics' end without one)" % (
                  order, said_lines[("end", "spin")]))
        return 1
    said = "; with a graphics backend's end in the link exit calls that once, before the exit-time function"
    if ("end", "interrupt") in got:
        at, took = interrupt
        if at is None or not INTERRUPT_AFTER - 0.5 <= at <= INTERRUPT_AFTER + 5 or took > INTERRUPT_AFTER + 15:
            print("FAIL timeend: Ctrl+C %.1f s into a run with a %d s limit: run_image says interrupted at %s, "
                  "the run took %.1f s (expected the interrupt near %.1f s and the end within seconds)" % (
                      INTERRUPT_AFTER, INTERRUPT_LIMIT, at, took, INTERRUPT_AFTER))
            return 1
        said += "; Ctrl+C %.1f s into a run with a %d s limit (the run ignores it, port/link.py takes it): the " \
               "same end, %.2f s after the signal, the run %.1f s in all" % (
                   at, INTERRUPT_LIMIT, got[("end", "interrupt")][8], took)
    print("ok   timeend: at the time limit the handler reports the signal and the run then ends through exit "
          "with %d (spinning: %.2f s after the signal; waiting in a system call: %.2f s), the exit-time "
          "function registered after main started runs and the static destructor does not; without "
          "port/link/time_limit.c it ends at the handler with %d and neither runs; run.txt's words: %s%s" % (
              link.TIME_STATUS, got[("end", "spin")][8], got[("end", "wait")][8], link.STOP_EXIT,
              got[("end", "spin")][9], said))
    return 0


def check_thread_stack(link, compile_cmd, out, drv, asm, compiler, rename):
    """Alternate signal stacks for host code's threads: a game
    file (THREADSTACK_GAME) linked with port/link/start.cpp, the stand-ins'
    handler, port/link/time_limit.c, the port runtime's fix-up
    (port/runtime/sse_fixup.c, which gives the stacks and writes the stack
    overflow's line) and host code (THREADSTACK_HOST) that starts a thread
    of its own with a 256 KB stack and uses it up. Linked as port/link.py
    links (port/link/thread_start.c and the wrap of the thread start, when
    the file's entry is in the link): the runtime's line names the thread
    (not the main thread, its stack kept, 256 KB) and the run image's report
    follows (STOP_EXIT); the counters say the threads were started through
    the entry and each given a stack. The control, the same link without the
    file and the wrap (a thread with no alternate stack),
    ends by SIGSEGV with nothing written, and so does the wrapped link with
    HALO2_PORT_FAULT_STACK=0. A host library's thread: a
    stand-in library (THREADSTACK_LIBRARY) loaded at run time starts a
    thread inside itself and uses its stack up; in the wrapped link, which
    is linked with THREAD_EXPORT_FLAG when the file defines the thread
    start's own name (thread_library_on) and then exports it
    (image_exports), the runtime's line and the run image's report follow
    as for the port's own thread, and the library's counters count it
    (the port's own stay at none, as the library's do in the port's own
    thread's run); in the link without the file, SIGSEGV with nothing
    written. The same library thread started with every
    signal blocked (PORT_TEST_LIBRARY_BLOCKED): the beginning lets the
    fault signals in, so the runtime's line and the report follow
    there too; and
    the census (PORT_TEST_CENSUS, a 3 s run to its time limit): a thread of
    the port's code, one a library starts with every signal blocked, and
    the C library's timer helper; thread_census reads the main thread,
    those two and time_limit.c's thread by their rows (each with the
    runtime's stack, the library's with its four blocked signals let in)
    and the helper with no row, blocking the fault signals. Then the
    exit-time functions, which run on
    time_limit.c's thread: one that writes through a null pointer, and one
    that uses that thread's stack up, each after the time limit's signal in
    the link without the wrap: the run image reports the fault (and the
    runtime's line the overflow), and time_end_note says so. The number of
    failures (0 or 1)."""
    def rel(p):
        return os.path.relpath(p, ROOT)
    if not hasattr(link, "THREAD_WRAP"):
        print("ok   threadstack: skipped (port/link.py does not wrap the thread start)")
        return 0
    tdir = out / "threadstack"
    if tdir.exists():
        shutil.rmtree(tdir)
    tdir.mkdir(parents=True)
    game, host = tdir / "threadstack-game.cpp", tdir / "threadstack-host.c"
    game.write_text(THREADSTACK_GAME)
    host.write_text(THREADSTACK_HOST)
    objs = {}
    for key, src in (("game", game), ("start", ROOT / "port" / "link" / "start.cpp")):
        obj = tdir / ("threadstack-%s.o" % key)
        q = link.run(list(compile_cmd) + ["-c", "-o", rel(obj), rel(src)])
        if q.returncode != 0:
            print("FAIL threadstack: %s does not compile: %s" % (rel(src), q.stderr[-500:]))
            return 1
        objs[key] = obj
    base = (["gcc", "-m32"] if compiler == "gcc" else ["clang", "--target=i686-linux-gnu"]) + link.PORT_C_FLAGS
    for key, src, folder in (("host", host, "port/link"), ("time", ROOT / "port" / "link" / "time_limit.c",
                                                             "port/link"),
                             ("wrap", ROOT / "port" / "link" / "thread_start.c", "port/link"),
                             ("fixup", ROOT / "port" / "runtime" / "sse_fixup.c", "port/runtime")):
        obj = tdir / ("threadstack-%s.o" % key)
        q = link.run((link.folder_c_command(folder) or base) + ["-c", "-o", rel(obj), rel(src)])
        if q.returncode != 0:
            print("FAIL threadstack: %s does not compile: %s" % (rel(src), q.stderr[-500:]))
            return 1
        objs[key] = obj
    sfile, sobj = tdir / "stand-ins.s", tdir / "stand-ins.o"
    sfile.write_text(link.standins_text([]))
    q = link.run(asm + ["-c", "-o", rel(sobj), rel(sfile)])
    if q.returncode != 0:
        print("FAIL threadstack: the stand-ins do not assemble: %s" % q.stderr[-500:])
        return 1
    objects = [objs["start"], objs["game"]]
    if rename:
        keys = [rel(o) for o in objects]
        tables = dict((k, link.read_symbols(ROOT / k)) for k in keys)
        names, _ = link.link_name_map(tables)
        if names:
            objects, _ = link.rename_objects(objects, keys, tables, names, tdir / "objects", 1)
    # the stand-in for a host library, built as a shared library of the host's
    library_on = hasattr(link, "thread_library_on")
    # the threads' table and census
    census_on = library_on and hasattr(link, "thread_census")
    lib_src, lib = tdir / "threadstack-library.c", tdir / "libthreadstack.so"
    if library_on:
        lib_src.write_text(THREADSTACK_LIBRARY)
        q = link.run((["gcc", "-m32"] if compiler == "gcc" else ["clang", "--target=i686-linux-gnu"]) +
                     ["-shared", "-fPIC", "-pthread", "-o", rel(lib), rel(lib_src)])
        if q.returncode != 0 or not lib.exists():
            print("FAIL threadstack: the stand-in library does not build: %s" % q.stderr[-500:])
            return 1
    images, exported = {}, {}
    for mode in ("wrapped", "plain"):
        extra = [objs["host"], objs["time"], objs["fixup"]] + ([objs["wrap"]] if mode == "wrapped" else [])
        tables = dict((rel(o), link.read_symbols(o)) for o in extra)
        wrap = link.thread_wrap_on(tables)
        if wrap != (mode == "wrapped"):
            print("FAIL threadstack: thread_wrap_on says %s for the %s link" % (wrap, mode))
            return 1
        takes = library_on and link.thread_library_on(tables)
        if library_on and takes != (mode == "wrapped"):
            print("FAIL threadstack: thread_library_on says %s for the %s link" % (takes, mode))
            return 1
        image = tdir / ("threadstack-%s.elf" % mode)
        q = link.run(drv + ["-no-pie", "-pthread", "-o", rel(image), rel(sobj)] + [rel(o) for o in objects] +
                     [rel(o) for o in extra] + (["-Wl,--wrap=" + link.THREAD_WRAP] if wrap else []) +
                     ([link.THREAD_EXPORT_FLAG] if takes else []))
        if q.returncode != 0 or not image.exists():
            print("FAIL threadstack: the %s link failed: %s" % (mode, q.stderr[-500:]))
            return 1
        images[mode] = image
        exported[mode] = library_on and link.image_exports(image, link.THREAD_WRAP)
    if library_on and (not exported["wrapped"] or exported["plain"]):
        print("FAIL threadstack: the thread start's own name among the images' exported names: %s (expected in "
              "the wrapped link's alone)" % exported)
        return 1
    got = {}
    library_env = {"PORT_TEST_LIBRARY_THREAD": str(lib)}
    for case, mode, env, limit in (("wrapped", "wrapped", {}, 30), ("plain", "plain", {}, 30),
                                   ("switched off", "wrapped", {"HALO2_PORT_FAULT_STACK": "0"}, 30),
                                   ("exit null", "plain", {"PORT_TEST_EXIT_FAULT": "null"}, 2),
                                   ("exit deep", "plain", {"PORT_TEST_EXIT_FAULT": "deep"}, 2)) + (
            (("library", "wrapped", library_env, 30), ("library plain", "plain", library_env, 30),
             ("library switched off", "wrapped", dict(library_env, HALO2_PORT_FAULT_STACK="0"), 30))
            if library_on else ()) + (
            (("library blocked", "wrapped", dict(library_env, PORT_TEST_LIBRARY_BLOCKED="1"), 30),
             ("library blocked plain", "plain", dict(library_env, PORT_TEST_LIBRARY_BLOCKED="1"), 30),
             ("census", "wrapped", dict(library_env, PORT_TEST_CENSUS="1"), 3))
            if census_on else ()):
        fields, note = link.progress_fields(images[mode], tdir)
        rows, ended = [], {}
        census = {"table": link.thread_table(images[mode])} if census_on else None
        status, outs, err = link.run_image(images[mode], tdir, limit, env=env, ended=ended,
                                           progress=(fields, rows), census=census)
        faults = list(link.FAULT_RE.finditer(err))
        over = link.runtime_overflows(err)
        counts = dict((f[0], f[2]) for f in link.progress_summary(fields, rows)[1]) if fields else {}
        line = link.progress_summary(fields, rows)[0] if fields else ""
        got[case] = dict(status=status, ended=ended.get("status"), signals=[int(f.group(1), 16) for f in faults],
                         over=over, counts=counts, line=line,
                         note=link.time_end_note(ended, err) if ended else None, tail=err[-600:], err=err[:2000],
                         census=census)
    fails = []
    w = got["wrapped"]
    started = w["counts"].get(link.THREAD_LABELS[0])
    given = w["counts"].get(link.THREAD_LABELS[1])
    if w["status"] != link.STOP_EXIT or w["signals"] != [11] or len(w["over"]) != 1 or w["over"][0]["main"] or \
            w["over"][0]["kb"] != 256 or not started or given != started:
        fails.append("wrapped: %r" % w)
    for case in ("plain", "switched off"):
        g = got[case]
        if g["status"] != -11 or g["signals"] or g["over"]:
            fails.append("%s: %r" % (case, g))
    if got["switched off"]["counts"].get(link.THREAD_LABELS[1]) != 0 or \
            not got["switched off"]["counts"].get(link.THREAD_LABELS[0]):
        fails.append("switched off counts: %r" % got["switched off"]["counts"])
    if got["plain"]["counts"]:
        fails.append("plain counts: %r" % got["plain"]["counts"])
    library_said = ""
    if library_on:
        own, lib_labels = link.THREAD_LABELS, link.THREAD_LIBRARY_LABELS
        if w["counts"].get(lib_labels[0]) != 0 or w["counts"].get(lib_labels[1]) != 0:
            fails.append("the port's own thread counted as a library's: %r" % w["counts"])
        g = got["library"]
        lstarted, lgiven = g["counts"].get(lib_labels[0]), g["counts"].get(lib_labels[1])
        if g["status"] != link.STOP_EXIT or g["signals"] != [11] or len(g["over"]) != 1 or g["over"][0]["main"] or \
                g["over"][0]["kb"] != 256 or lstarted != 1 or lgiven != 1 or \
                "port test: library thread ready" not in g["err"]:
            fails.append("library: %r" % g)
        p = got["library plain"]
        if p["status"] != -11 or p["signals"] or p["over"] or p["counts"] or \
                "port test: library thread ready" not in p["err"]:
            fails.append("library plain: %r" % p)
        o = got["library switched off"]
        if o["status"] != -11 or o["signals"] or o["over"] or o["counts"].get(lib_labels[0]) != 1 or \
                o["counts"].get(lib_labels[1]) != 0:
            fails.append("library switched off: %r" % o)
        library_said = "; a thread a host library starts inside itself (a stand-in library loaded at run time, " \
            "256 KB): the image exports its own %s, so the library's start comes through it: the runtime's line " \
            "(%s) and the run image's report, exit %d, and %s; without the file, and with " \
            "HALO2_PORT_FAULT_STACK=0, SIGSEGV with nothing written" % (
                link.THREAD_WRAP, link.runtime_overflow_words(g["over"][0]) if g["over"] else "none", g["status"],
                g["line"])
    census_said = ""
    if census_on:
        lib_labels = link.THREAD_LIBRARY_LABELS
        g = got["library blocked"]
        if g["status"] != link.STOP_EXIT or g["signals"] != [11] or len(g["over"]) != 1 or g["over"][0]["main"] or \
                g["over"][0]["kb"] != 256 or g["counts"].get(lib_labels[0]) != 1 or \
                g["counts"].get(lib_labels[1]) != 1:
            fails.append("library blocked: %r" % g)
        p = got["library blocked plain"]
        if p["status"] != -11 or p["signals"] or p["over"]:
            fails.append("library blocked plain: %r" % p)
        c = got["census"]
        threads = (c["census"] or {}).get("threads") or {}
        kinds = sorted("past" if t["what"] is None else "main" if t["what"] & link.THREAD_MAIN else
                       "library" if t["what"] & link.THREAD_LIBRARY else "port" for t in threads.values())
        by = dict(("past" if t["what"] is None else "main" if t["what"] & link.THREAD_MAIN else
                   "library" if t["what"] & link.THREAD_LIBRARY else "port", t) for t in threads.values())
        # the main thread, the port's waiting thread, the library's, the C
        # library's timer helper, and time_limit.c's thread (the port's code)
        if "port test: census ready" not in c["err"] or kinds != ["library", "main", "past", "port", "port"] or \
                not all(by[k]["what"] & link.THREAD_GIVEN for k in ("main", "port", "library")) or \
                not by["library"]["what"] & link.THREAD_OPENED or by["library"]["blocked"] or \
                by["library"]["what"] & 15 * link.THREAD_BLOCKED != 15 * link.THREAD_BLOCKED or \
                by["port"]["what"] & (link.THREAD_OPENED | 15 * link.THREAD_BLOCKED) or \
                by["port"]["blocked"] or 11 not in by["past"]["blocked"] or c["census"].get("taken") != 4:
            fails.append("census: %r" % dict(c, err=c["err"][-300:]))
        # the words for a mask read while a handler of a fault signal ran
        # (blocked in some reads, not all) and for a thread with no row
        made = {"pid": 10, "taken": 2, "read": 2, "threads": {
            10: {"name": "main", "blocked": [], "passing": [11], "what": link.THREAD_MAIN | link.THREAD_GIVEN},
            11: {"name": "helper", "blocked": [11, 7, 4, 8], "passing": [], "what": None}}}
        mw, hw, sw = link.census_thread_words(made, 10), link.census_thread_words(made, 11), \
            link.census_summary(made)
        if "lets the fault signals in (a bad address blocked in a read of its mask but not in every one" not in mw \
                or not hw.startswith("started past the image's thread start") or \
                "blocks a bad address, a bus error, an illegal instruction, an arithmetic fault" not in hw or \
                "1 with a fault signal blocked in some of %d reads" % link.CENSUS_MASK_READS not in sw or \
                "1 started past the image's thread start (the C library's own, by its inner name), 1 of them " \
                "blocking a fault signal" not in sw:
            fails.append("census words: %r / %r / %r" % (mw, hw, sw))
        census_said = "; a library's thread started with every signal blocked: %s, exit %d (without the file, " \
            "SIGSEGV with nothing written); the census at the time limit: " \
            "%s" % (link.runtime_overflow_words(g["over"][0]) if g["over"] else "none", g["status"],
                    link.census_summary(c["census"]))
    for case, over_kb in (("exit null", None), ("exit deep", 64)):
        g = got[case]
        if g["status"] is not None or g["ended"] != link.STOP_EXIT or g["signals"] != [link.TIME_SIGNAL, 11] or \
                not (g["note"] or "").startswith("its exit began, then a fault ended it: the run image reported "
                                                 "signal 11") or \
                (over_kb is None and g["over"]) or \
                (over_kb is not None and (len(g["over"]) != 1 or g["over"][0]["main"] or
                                          g["over"][0]["kb"] != over_kb)):
            fails.append("%s: %r" % (case, g))
    if fails:
        print("FAIL threadstack: %s" % "; ".join(fails))
        return 1
    print("ok   threadstack: a thread host code starts (256 KB) and uses up: linked with port/link/thread_start.c "
          "and the wrap, the runtime's line (%s) and the run image's report, exit %d, and %s; without them, and "
          "with HALO2_PORT_FAULT_STACK=0, SIGSEGV with nothing written%s%s; an exit-time function after the time "
          "limit, on time_limit.c's thread: a null write: %s; a stack overflow: %s" % (
              link.runtime_overflow_words(w["over"][0]), w["status"], w["line"], library_said, census_said,
              got["exit null"]["note"], got["exit deep"]["note"]))
    return 0


INTERRUPT_AFTER = 1.5       # seconds into the run the check's Ctrl+C comes
INTERRUPT_LIMIT = 60        # the run's time limit then (never reached)


def press_ctrl_c(link):
    """Ctrl+C as a terminal gives it: SIGINT to the run (each process this
    one started) and to this process's main thread, which waits in
    run_image. Says whether a run was there to get it."""
    kids = link.run_children(os.getpid())
    for k in kids:
        try:
            os.kill(k, signal.SIGINT)
        except OSError:
            pass
    if kids:
        signal.pthread_kill(threading.main_thread().ident, signal.SIGINT)
    return bool(kids)


# a signal from outside (port/link/time_limit.c's handler): the
# game's main registers an exit-time function, says it is ready and spins;
# with PORT_TEST_EXIT_WAIT set the exit-time function then waits 30 s (a
# second signal must not wait for it)
SIGNALEND_SOURCE = r"""
// generated by port/link/link_test.py
extern "C" int __cdecl write(int fd, const void *data, unsigned long size);
extern "C" int __cdecl atexit(void (__cdecl *function)(void));
extern "C" char *__cdecl getenv(const char *name);
extern "C" unsigned int __cdecl sleep(unsigned int seconds);
struct port_test_static
{
	port_test_static() {}
	~port_test_static() { write(2, "port test: destructor ran\n", 26); }
};
port_test_static port_test_object;
volatile int port_test_spins;
static void __cdecl port_test_later(void)
{
	write(2, "port test: later ran\n", 21);
	if (getenv("PORT_TEST_EXIT_WAIT"))
	{
		write(2, "port test: later waits\n", 23);
		sleep(30);
		write(2, "port test: later done\n", 22);
	}
}
void program_run()
{
	atexit(port_test_later);
	write(2, "port test: ready\n", 17);
	for (;;)
		port_test_spins++;
}
"""
SIGNALEND_WAIT = 15         # seconds a case's run may take to get ready, and to end after its signal


def signal_end_run(image, cwd, err_path, sends, ignore_interrupt=False, env=None):
    """Runs image straight from here (not through run_image), its three
    signals from outside at their default action (or the interrupt ignored,
    as port/link.py starts a run), in a session of its own; once it says it
    is ready, sends each (signal, the line to wait for first or None). Its
    end: (status, None when it never ended; its standard error; seconds
    from the first signal to the end; whether it was still going one second
    after a signal that it ignores)."""
    def child():
        for n in (signal.SIGINT, signal.SIGTERM, signal.SIGHUP):
            signal.signal(n, signal.SIG_DFL)
        if ignore_interrupt:
            signal.signal(signal.SIGINT, signal.SIG_IGN)
        signal.pthread_sigmask(signal.SIG_SETMASK, [])
    with open(err_path, "wb") as fe:
        proc = subprocess.Popen([str(image)], cwd=str(cwd), stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL,
                                stderr=fe, preexec_fn=child, start_new_session=True,
                                env=dict(os.environ, **(env or {})))

    def err():
        return err_path.read_bytes().decode("latin-1")

    def wait_for(text):
        until = time.monotonic() + SIGNALEND_WAIT
        while time.monotonic() < until and proc.poll() is None:
            if text in err():
                return True
            time.sleep(0.05)
        return text in err()
    t0, held = None, None
    try:
        if not wait_for("port test: ready"):
            proc.kill()
            proc.wait()
            return None, err(), None, None
        for number, first in sends:
            if first and not wait_for(first):
                break
            if t0 is None:
                t0 = time.monotonic()
            proc.send_signal(number)
            if ignore_interrupt and number == signal.SIGINT:
                time.sleep(1)
                held = proc.poll() is None
        try:
            status = proc.wait(SIGNALEND_WAIT)
        except subprocess.TimeoutExpired:
            status = None
        return status, err(), time.monotonic() - t0 if t0 else None, held
    finally:
        if proc.poll() is None:
            proc.kill()
            proc.wait()


def check_signal_end(link, compile_cmd, out, drv, asm, compiler, rename):
    """A signal from outside: the
    interrupt, a termination request or a hang-up, at its default action
    when main starts, ends a run through exit and then by the same signal
    (port/link/time_limit.c's handler, port/link/start.cpp's end of a
    run): a game file whose main registers an exit-time function and spins,
    linked with start.cpp and time_limit.c, run straight from here. Ctrl+C
    and a hang-up (with the stand-ins, as in a run image) and a termination
    request (without them): the thread's line, the exit-time function run,
    the static destructor not, and the process ended by that signal. Not
    taken: the termination request in an image with the stand-ins (their
    handler, the time limit's way: TIME_STATUS) and the interrupt where it
    is ignored at the start (port/link.py's own runs: the run goes on; then
    the time limit's way). A second Ctrl+C while the exit-time function
    waits ends the process at once by it. The control, the same link
    without time_limit.c, ends at Ctrl+C by it with no exit-time function.
    The number of failures (0 or 1)."""
    def rel(p):
        return os.path.relpath(p, ROOT)
    if not hasattr(link, "SIGNAL_END_LINE_RE"):
        print("FAIL signalend: port/link.py has no SIGNAL_END_LINE_RE")
        return 1
    sdir = out / "signalend"
    if sdir.exists():
        shutil.rmtree(sdir)
    sdir.mkdir(parents=True)
    game = sdir / "signalend-game.cpp"
    game.write_text(SIGNALEND_SOURCE)
    objs = {}
    for key, src in (("game", game), ("start", ROOT / "port" / "link" / "start.cpp")):
        obj = sdir / ("signalend-%s.o" % key)
        q = link.run(list(compile_cmd) + ["-c", "-o", rel(obj), rel(src)])
        if q.returncode != 0:
            print("FAIL signalend: %s does not compile: %s" % (rel(src), q.stderr[-500:]))
            return 1
        objs[key] = obj
    pcmd = link.folder_c_command("port/link") or (
        (["gcc", "-m32"] if compiler == "gcc" else ["clang", "--target=i686-linux-gnu"]) + link.PORT_C_FLAGS)
    tobj = sdir / "time_limit.o"
    q = link.run(pcmd + ["-c", "-o", rel(tobj), "port/link/time_limit.c"])
    if q.returncode != 0:
        print("FAIL signalend: port/link/time_limit.c does not compile: %s" % q.stderr[-500:])
        return 1
    sfile, sobj = sdir / "stand-ins.s", sdir / "stand-ins.o"
    sfile.write_text(link.standins_text([]))
    q = link.run(asm + ["-c", "-o", rel(sobj), rel(sfile)])
    if q.returncode != 0:
        print("FAIL signalend: the stand-ins do not assemble: %s" % q.stderr[-500:])
        return 1
    objects = [objs["start"], objs["game"]]
    if rename:
        keys = [rel(o) for o in objects]
        tables = dict((k, link.read_symbols(ROOT / k)) for k in keys)
        names, _ = link.link_name_map(tables)
        if names:
            objects, _ = link.rename_objects(objects, keys, tables, names, sdir / "objects", 1)
    images = {}
    for mode, extra in (("end", [sobj, tobj]), ("plain", [tobj]), ("control", [sobj])):
        image = sdir / ("signalend-%s.elf" % mode)
        q = link.run(drv + ["-no-pie", "-o", rel(image)] + [rel(o) for o in extra[:1] if o == sobj] +
                     [rel(o) for o in objects] + [rel(o) for o in extra if o != sobj])
        if q.returncode != 0 or not image.exists():
            print("FAIL signalend: the %s link failed: %s" % (mode, q.stderr[-500:]))
            return 1
        images[mode] = image
    INT, TERM, HUP = signal.SIGINT, signal.SIGTERM, signal.SIGHUP
    # (case, image, [(signal, wait for)], interrupt ignored, environment,
    #  the status, the signal the thread's line names (None: no such line),
    #  the time limit's line, the exit-time function ran)
    cases = (
        ("Ctrl+C", "end", [(INT, None)], False, None, -INT, INT, False, True),
        ("a hang-up", "end", [(HUP, None)], False, None, -HUP, HUP, False, True),
        ("a termination request without the stand-ins", "plain", [(TERM, None)], False, None, -TERM, TERM, False,
         True),
        ("a termination request with the stand-ins (their handler: the time limit's way)", "end", [(TERM, None)],
         False, None, link.TIME_STATUS, None, True, True),
        ("Ctrl+C ignored at the start (port/link.py's runs), then a termination request", "end",
         [(INT, None), (TERM, None)], True, None, link.TIME_STATUS, None, True, True),
        ("a second Ctrl+C while the exit-time function waits", "end",
         [(INT, None), (INT, "port test: later waits")], False, {"PORT_TEST_EXIT_WAIT": "1"}, -INT, INT, False,
         True),
        ("Ctrl+C without time_limit.c (the control)", "control", [(INT, None)], False, None, -INT, None, False,
         False),
    )
    fails, said = [], []
    for i, (what, mode, sends, ignore, env, want_status, want_line, want_time, want_later) in enumerate(cases):
        status, err, took, held = signal_end_run(images[mode], sdir, sdir / ("case%d-stderr.txt" % i), sends,
                                                 ignore, env)
        lines = link.SIGNAL_END_LINE_RE.findall(err)
        got = (status, int(lines[0][0]) if lines else None, len(lines), bool(link.TIME_LINE_RE.search(err)),
               "later ran" in err, "destructor ran" in err)
        want = (want_status, want_line, 1 if want_line else 0, want_time, want_later, False)
        if took is None:
            fails.append("%s: the run never said it was ready (status %s)" % (what, status))
            continue
        if got != want:
            fails.append("%s: status %s, the thread's line %s (%d), the time limit's line %s, the exit-time "
                         "function %s, the destructor %s (expected %s)" % (what, got[0], got[1], got[2], got[3],
                                                                           got[4], got[5], want))
            continue
        if ignore and not held:
            fails.append("%s: the run ended at the ignored interrupt" % what)
            continue
        if "second" in what and ("later done" in err or took > 10):
            fails.append("%s: the second signal waited for the exit-time function (%.1f s; %s)" % (
                what, took, "it finished" if "later done" in err else "it did not finish"))
            continue
        said.append("%s %.2f s" % (what.split(" (")[0].split(",")[0], took))
    shutil.rmtree(sdir, ignore_errors=True)
    if fails:
        print("FAIL signalend: " + "; ".join(fails))
        return 1
    print("ok   signalend: Ctrl+C, a hang-up and (with no other handler) a termination request end a run "
          "through exit (the thread's line, the exit-time function run, the static destructor not) and then by "
          "the same signal; the stand-ins' termination request keeps the time limit's way (%d) and so does a "
          "run that ignores Ctrl+C from its start; a second Ctrl+C ends it at once; without time_limit.c "
          "Ctrl+C ends it at once with no exit-time function (from the first signal to the end: %s)" % (
              link.TIME_STATUS, ", ".join(said)))
    return 0


def interrupted_run(link, image, cwd, ended, after, limit):
    """run_image with a long time limit and press_ctrl_c `after` seconds
    in: (status, standard output, standard error or None when the interrupt
    went past run_image, seconds in all)."""
    timer = threading.Timer(after, press_ctrl_c, [link])
    # Python's own handler, as in a terminal (a shell starts a program in
    # the background with the interrupt ignored, which a run would inherit)
    before = signal.signal(signal.SIGINT, signal.default_int_handler)
    t0 = time.monotonic()
    timer.start()
    try:
        status, outs, err = link.run_image(image, cwd, limit, ended=ended)
    except KeyboardInterrupt:
        return None, "", None, time.monotonic() - t0
    finally:
        timer.cancel()
        signal.signal(signal.SIGINT, before if before is not None else signal.SIG_DFL)
    return status, outs, err, time.monotonic() - t0


def check_reuse(link, out):
    """--reuse: command_key, source_state and its like, and reusable on files
    made here, and windows_wait at Ctrl+C with a plain host program in
    place of Wine. The number of failures (0 or 1)."""
    if not hasattr(link, "command_key"):
        print("FAIL reuse: port/link.py has no command_key")
        return 1
    rdir = out / "reuse"
    if rdir.exists():
        shutil.rmtree(rdir)
    rdir.mkdir(parents=True)
    fails = []
    # the object's path left out; a flag kept
    a = ["clang++", "-O0", "-c", "-o", "build/port/one/obj/x.o", "src/x.cpp"]
    b = a[:4] + ["build/port/two/obj/x.o", "src/x.cpp"]
    if link.command_key(a) != link.command_key(b):
        fails.append("the object's path counts: %s" % link.command_key(a))
    if link.command_key(a) == link.command_key(["clang++", "-O2"] + a[2:]):
        fails.append("a changed flag does not count")
    if link.command_key(a) == link.command_key(a[:5] + ["src/y.cpp"]):
        fails.append("another source does not count")
    # a generated unit under the tag's folder (the Windows keep units)
    one, two = rdir / "one", rdir / "two"

    def unit_cmd(tag):
        return ["clang++", "-c", "-o", str(tag / "keep" / "x.obj"), str(tag / "keep" / "x.cpp")]
    if link.command_key(unit_cmd(one), one) != link.command_key(unit_cmd(two), two):
        fails.append("a unit under another tag's folder does not count: %s" % link.command_key(unit_cmd(one), one))
    if link.command_key(unit_cmd(one), one) == link.command_key(unit_cmd(two), one):
        fails.append("a unit outside the tag's folder counts as one inside it")
    # source_state: a .cpp and a .inl included by name are followed, a header is not; the texts count, never the times
    files = {"a.cpp": '#include "x.h"\n#include "b.cpp"\n', "b.cpp": '  #  include "c.inl"\n',
             "c.inl": "int c;\n", "x.h": "int x;\n"}
    for name, text in files.items():
        (rdir / name).write_text(text)
    (rdir / "include").mkdir()
    (rdir / "include" / "y.h").write_text('#include "../b.cpp"\n')

    def states():
        link._STATES.clear()
        return dict(a=link.source_state(rdir / "a.cpp"), b=link.source_state(rdir / "b.cpp"),
                    rest=link.source_state(rdir / "b.cpp", own=False), headers=link.headers_state(rdir),
                    made=link.made_of(rdir / "a.cpp"))
    first = states()

    def moved(name, text=None, when=None):
        """the states that are others once the file holds text, or has another time; then as it was"""
        f = rdir / name
        s = f.stat()
        if text is not None:
            f.write_text(text)
        os.utime(f, ns=(s.st_atime_ns, s.st_mtime_ns if when is None else when))
        now = states()
        f.write_text(files.get(name, '#include "../b.cpp"\n'))
        return "".join(k[0] for k in sorted(first) if now[k] != first[k])
    got = [moved("a.cpp", "int a;\n"), moved("b.cpp", '#include "c.inl" \n'), moved("c.inl", "int d;\n"),
           moved("x.h", "int y;\n"), moved("include/y.h", "int y;\n"), moved("a.cpp", None, 10 ** 9)]
    if got != ["am", "abhm", "abhmr", "", "h", ""] or None in first.values():
        fails.append("the states that follow a changed text (a.cpp, b.cpp, c.inl, a header a source names, a header of the "
                     "tree, a time alone): %s" % got)
    link._STATES.clear()
    if link.source_state(rdir / "gone.cpp") is not None or link.made_of(rdir / "gone.cpp") is not None:
        fails.append("a file that is not there has a state")
    # the compilers: their own files, what they load, the host's libraries, and what they read of the environment
    tools, before = link.tool_files(), dict(link._READ)
    if not any("clang" in os.path.basename(f) for f in tools) or not any("libstdc++" in f for f in tools) or \
            not any(os.path.basename(f).startswith("libLLVM") for f in tools) and link.shared_libraries(
                os.path.realpath(shutil.which("clang")))[:1] and "libLLVM" in " ".join(
                    link.shared_libraries(os.path.realpath(shutil.which("clang")))):
        fails.append("the compilers' files: %s" % tools)
    had = os.environ.pop("CPATH", None)
    try:
        one_state = states()["made"]
        link._READ[tools[0]] = [1, 2, 3]
        other = states()["made"]
        link._READ.update(before)
        os.environ["CPATH"] = str(rdir)
        third = states()["made"]
    finally:
        os.environ.pop("CPATH", None)
        if had is not None:
            os.environ["CPATH"] = had
    if len(set((one_state, other, third))) != 3:
        fails.append("another compiler, or another CPATH, makes the same objects")
    # a file changed while the link runs: the records of the objects made of it go, a header's change takes all
    for changed, want in (("c.inl", ["b.cmd"]), ("x.h", ["b.cmd", "x.cmd"]), (None, [])):
        link._READ.clear(), link._STATES.clear(), link._WRITTEN.clear()
        (rdir / "own.cpp").write_text("int own;\n")
        link.text_state(rdir / "x.h")
        link.write_record(rdir / "b.cmd", "b", rdir / "b.cpp")
        link.write_record(rdir / "x.cmd", "x", rdir / "own.cpp")
        if changed:
            s = (rdir / changed).stat()
            (rdir / changed).write_text((rdir / changed).read_text())
            os.utime(rdir / changed, ns=(s.st_atime_ns, s.st_mtime_ns))
        said = link.changed_meanwhile()
        gone = [n for n in ("b.cmd", "x.cmd") if not (rdir / n).exists()]
        if gone != want or [os.path.basename(f) for f in said] != ([changed] if changed else []):
            fails.append("%s changed while the link ran: said %s, the records gone %s" % (changed, said, gone))
    link._READ.clear(), link._STATES.clear(), link._WRITTEN.clear()
    # a Windows object's record, built under one tag and copied to another
    obj = one / "keep" / "x.obj"
    obj.parent.mkdir(parents=True)
    obj.write_bytes(b"object")
    obj.with_suffix(".cmd").write_text(link.reuse_record(unit_cmd(one), one, "the kind", "digest", "texts"))
    (two / "keep").mkdir(parents=True)
    for f in (obj, obj.with_suffix(".cmd")):
        shutil.copy2(f, two / "keep" / f.name)
    copy = two / "keep" / "x.obj"
    kept = link.reusable(copy, [(unit_cmd(two), "digest")], "texts", two)
    if not kept or kept.get("kind") != "the kind":
        fails.append("reusable: a copied object with its record is not kept (%s)" % kept)
    for made in ("other texts", None):
        if link.reusable(copy, [(unit_cmd(two), "digest")], made, two) is not None:
            fails.append("reusable: an object made of %s is kept" % (made or "a file that cannot be read"))
    if link.reusable(copy, [(unit_cmd(two), "other")], "texts", two) is not None:
        fails.append("reusable: an object whose unit's text changed is kept")
    if link.reusable(copy, [(["clang++", "-O2"] + unit_cmd(two)[1:], "digest")], "texts", two) is not None:
        fails.append("reusable: an object built by another command is kept")
    if link.reusable(copy, [(["clang++", "-O2"] + unit_cmd(two)[1:], "digest"), (unit_cmd(two), "digest")],
                     "texts", two) is None:
        fails.append("reusable: the second of two commands (the stand-in headers' retry) is not taken")
    copy.with_suffix(".cmd").unlink()
    if link.reusable(copy, [(unit_cmd(two), "digest")], "texts", two) is not None:
        fails.append("reusable: an object with no record is kept")
    json.loads(obj.with_suffix(".cmd").read_text())
    # the Windows run's wait: a plain program, its own status; at Ctrl+C
    # (which the program gets too) its status, never stopped from here
    # the port's own objects: two of the tree's files built,
    # kept by a second build, and built again once one's form or the
    # command changed, its object's record is gone or it no longer compiles
    form = rdir / "blocks_form.c"
    names = ["port/library/blocks.c", "port/link/pad.c"]
    form.write_text("int port_test_reuse_form(void) { return 1; }\n")

    def port_build(folder, **more):
        ns = argparse.Namespace(**dict(dict(
            compiler="clang", scratch_sources={names[0]: os.path.relpath(form, ROOT)}, port_opt=None, define=[],
            online_native=False, target="msvc-elf", no_linux_names=False, no_member_tables=False, stand_in=[],
            jobs=2, reuse=True), **more))
        only = link.port_link_files
        link.port_link_files = lambda root=None: names
        link._STATES.clear()
        try:
            rows = link.build_port_sources(ns, [], rdir / folder)
        finally:
            link.port_link_files = only
        return [r["file"] for r in rows] == names and [
            "kept" if r.get("reused") else r["status"] for r in rows]
    got = [port_build("own"), port_build("own"), port_build("own", reuse=False)]
    shutil.copytree(rdir / "own", rdir / "copied")
    got += [port_build("copied"), port_build("own", define=["PORT_TEST_REUSE=1"]), port_build("own")]
    (rdir / "own" / "port" / "port__link__pad.cmd").unlink()
    got.append(port_build("own"))
    # the same size and an old date, as a file put back from a copy has
    form.write_text("int port_test_reuse_form(void) { return 2; }\n")
    os.utime(form, (10 ** 9, 10 ** 9))
    got.append(port_build("own"))
    form.write_text("int port_test_reuse_form(void) { return no_such_name_r343; }\n")
    os.utime(form, (10 ** 9, 10 ** 9))
    got.append(port_build("own"))
    want = [["built", "built"], ["kept", "kept"], ["built", "built"], ["kept", "kept"], ["built", "built"],
            ["built", "built"], ["kept", "built"], ["built", "kept"], ["failed", "kept"]]
    if got != want or (rdir / "own" / "port" / "port__library__blocks.o").exists():
        fails.append("the port's own objects: %s, expected %s; after a compile that failed its object %s" % (
            got, want, "is still there" if (rdir / "own" / "port" / "port__library__blocks.o").exists() else "went"))
    said = ""
    if hasattr(link, "windows_wait"):
        env = dict(os.environ)
        plain = link.windows_wait(["sh", "-c", "exit 3"], str(rdir), env, subprocess.DEVNULL, subprocess.DEVNULL,
                                  None)
        timer = threading.Timer(1.0, press_ctrl_c, [link])
        before = signal.signal(signal.SIGINT, signal.default_int_handler)
        timer.start()
        try:
            stopped = link.windows_wait(["sleep", "30"], str(rdir), env, subprocess.DEVNULL, subprocess.DEVNULL,
                                        None)
        except KeyboardInterrupt:
            stopped = ("the interrupt went past windows_wait", None)
        finally:
            timer.cancel()
            signal.signal(signal.SIGINT, before if before is not None else signal.SIG_DFL)
        if plain != (3, None):
            fails.append("windows_wait: a program's exit 3 reads %s" % (plain,))
        if stopped[0] != -signal.SIGINT or stopped[1] is None or not 0.5 <= stopped[1] <= 6:
            fails.append("windows_wait at Ctrl+C: %s (expected the program's end by the interrupt, -%d, near "
                         "1 s)" % (stopped, signal.SIGINT))
        else:
            said = "; the Windows run's wait at Ctrl+C: the program's own end (status %d), %.1f s in" % stopped
    shutil.rmtree(rdir)
    if fails:
        print("FAIL reuse: " + "; ".join(fails))
        return 1
    print("ok   reuse: a command compares with the object's path left out and the tag's folder written from the "
          "folder (an object copied from another tag counts; a changed flag or source does not); what an object is made "
          "of goes by the texts, not the times: its source, a .cpp and a .inl included by name, every header, the "
          "compilers and what they read of the environment; a file changed while the link ran takes its objects' "
          "records with it; a Windows object's record is kept for the "
          "same command and text, from either of two commands, and refused when the object is made of other texts, "
          "its unit's text changed or the record is gone; the port's own objects kept by the same rule, "
          "one whose file no longer compiles deleted%s" % said)
    return 0


# two game files that share names, and what each means by them (check_names)
NAMES_SHARED = r"""
// generated by port/link/link_test.py
int port_test_seen(int);
inline int port_test_same(int a) { return port_test_seen(port_test_helper(a)) + 3; }
inline int port_test_switch(int a)
{
	switch (a) { case 0: return 11; case 1: return 5; case 2: return 7; case 3: return 2; case 4: return 9; case 5: return 1; }
	return 0;
}
inline int port_test_constant(int a) { return a + PORT_TEST_NUMBER; }
inline const char *port_test_text(void) { return PORT_TEST_TEXT; }
inline int port_test_deep(int a) { return port_test_other(a); }
inline int port_test_own(void) { return ++port_test_count; }
struct s_port_test_table
{
	PORT_TEST_SLOTS
	int value;
};
inline int s_port_test_table::first(void) { return 1; }
inline int s_port_test_table::second(void) { return 2; }
struct s_port_test_opaque;
struct s_port_test_untold { virtual s_port_test_opaque told(void); int value; };
int PORT_TEST_USE(int a)
{
	s_port_test_table table;
	s_port_test_table *volatile p = &table;
	return port_test_same(a) + port_test_switch(a) + port_test_constant(a) + port_test_text()[0] + port_test_deep(a) +
		port_test_own() + p->first() + port_test_strong(a);
}
"""
NAMES_SOURCES = {
    "first": r"""
static int port_test_inner(int a) { return a + 1; }
static int port_test_helper(int a) { return port_test_inner(a) * 2; }
static int port_test_other(int a) { return a + 100; }
static int port_test_count = 1;
int port_test_strong(int a);
#define PORT_TEST_NUMBER 1000
#define PORT_TEST_TEXT "one"
#define PORT_TEST_SLOTS virtual int first(void); virtual int second(void);
#define PORT_TEST_USE port_test_use_first
struct s_port_test_result { char value; s_port_test_result(char v) : value(v) {} };
struct s_port_test_kept { int a, b; };
struct s_port_test_given { int a; };
struct s_port_test_right { int a, b, c; };
struct s_port_test_long { int a, b; };
struct s_port_test_part { int a, b, c; };
s_port_test_result port_test_result(int a) { return s_port_test_result((char)a); }
s_port_test_kept port_test_kept(int a) { s_port_test_kept k; k.a = a; k.b = 1; return k; }
int port_test_given(s_port_test_given g, int a) { return g.a + a; }
s_port_test_right port_test_right(s_port_test_right r) { r.a++; return r; }
extern "C" int __cdecl port_test_left(int a) { return a; }
s_port_test_long port_test_long;
s_port_test_part port_test_part;
int port_test_seen(int a) { return a; }
""" + NAMES_SHARED + r"""
s_port_test_opaque *port_test_nothing;
struct s_port_test_opaque { int a, b, c; };
s_port_test_opaque s_port_test_untold::told(void) { s_port_test_opaque o; o.a = value; return o; }
""",
    "second": r"""
static int port_test_other(int a) { return a + 200; }
static int port_test_inner(int a) { return a + 1; }
static int port_test_between(int a) { return a ^ 5; }
static int port_test_helper(int a) { return port_test_inner(a) * 2; }
static int port_test_count = 1;
int port_test_strong(int a) { return a - 6; }
int port_test_apart(int a) { return port_test_between(a) + port_test_helper(a); }
#define PORT_TEST_NUMBER 2000
#define PORT_TEST_TEXT "two"
#define PORT_TEST_SLOTS virtual int second(void); virtual int first(void);
#define PORT_TEST_USE port_test_use_second
struct s_port_test_result { int value; s_port_test_result(int v) : value(v) {} };
struct s_port_test_kept { int a, b; s_port_test_kept(int v) : a(v), b(v) {} };
struct s_port_test_given { int a, b; };
struct s_port_test_right { int a, b, c; };
struct s_port_test_long { int a, b, c; };
struct s_port_test_part { int a, b; };
s_port_test_result port_test_result(int a);
s_port_test_kept port_test_kept(int a);
int port_test_given(s_port_test_given g, int a);
s_port_test_right port_test_right(s_port_test_right r);
extern "C" void __cdecl port_test_left(int a);
extern s_port_test_long port_test_long;
extern s_port_test_part port_test_part;
""" + NAMES_SHARED + r"""
struct s_port_test_derived : s_port_test_untold { virtual int more(void); };
int s_port_test_derived::more(void) { return value; }
int port_test_calls_them(int a)
{
	s_port_test_given g; g.a = a; g.b = a;
	s_port_test_right r; r.a = r.b = r.c = a;
	s_port_test_derived d;
	s_port_test_derived *volatile p = &d;
	port_test_left(a);
	return port_test_result(a).value + port_test_kept(a).a + port_test_given(g, a) + port_test_right(r).a +
		port_test_long.c + port_test_part.a + p->more();
}
""",
    "third": r"""
// generated by port/link/link_test.py
inline int port_test_strong(int a) { return a - 7; }
int port_test_use_third(int a) { return port_test_strong(a); }
"""}
# two C files as the port's own are built: their texts and constants lie in
# pools of the file, so the same one lies elsewhere in each
NAMES_C = r"""
#define WEAK __attribute__((weak))
const char *port_test_only(void) { return PORT_TEST_BEFORE; }
const unsigned short *port_test_only_wide(void) { return (const unsigned short *)PORT_TEST_BEFORE_WIDE; }
double port_test_only_number(double a) { return a * PORT_TEST_BEFORE_NUMBER; }
WEAK const char *port_test_c_same(void) { return "the same"; }
WEAK const char *port_test_c_text(void) { return PORT_TEST_TEXT; }
WEAK const unsigned short *port_test_c_wide_same(void) { return (const unsigned short *)L"the same"; }
WEAK const unsigned short *port_test_c_wide(void) { return (const unsigned short *)PORT_TEST_WIDE; }
WEAK double port_test_c_number_same(double a) { return a * 1.25; }
WEAK double port_test_c_number(double a) { return a * PORT_TEST_NUMBER; }
"""
NAMES_C_DEFINES = (
    '#define PORT_TEST_BEFORE "before"\n#define PORT_TEST_BEFORE_WIDE L"before"\n#define PORT_TEST_BEFORE_NUMBER 3.5\n'
    '#define PORT_TEST_TEXT "one text"\n#define PORT_TEST_WIDE L"tex1"\n#define PORT_TEST_NUMBER 2.25\n',
    '#define PORT_TEST_BEFORE "well before"\n#define PORT_TEST_BEFORE_WIDE L"well before"\n'
    '#define PORT_TEST_BEFORE_NUMBER 4.5\n'
    '#define PORT_TEST_TEXT "one next"\n#define PORT_TEST_WIDE L"tex2"\n#define PORT_TEST_NUMBER 2.75\n')
NAMES_MAIN = r"""
#include <stdio.h>
extern int constant(int) __asm__("?port_test_constant@@YIHH@Z");
int main(void)
{
	printf("%d\n", ((int (__attribute__((fastcall)) *)(int))constant)(1));
	return 0;
}
"""


def check_names(link, compile_cmd, out, drv, compiler, ms_names):
    """One name, two meanings: body_rows on the objects of
    NAMES_SOURCES and what the linked program answers with, port/link/reach.py
    --names' rows on the same files, and names_against_known's words. The
    number of failures (0 or 1)."""
    ndir = out / "names"
    if ndir.exists():
        shutil.rmtree(ndir)
    ndir.mkdir(parents=True)
    bad = []

    def rel(p):
        return os.path.relpath(p, ROOT)
    known = {("body", "a"): (2, "why a"), ("body", "b"): (2, "why b"), ("body", "c"): (3, "why c")}
    words, new, gone = link.names_against_known({("body", "a"): 2, ("body", "b"): 3, ("body", "d"): 2}, known)
    if new != [("body", "b"), ("body", "d")] or gone != [("body", "c")] or words[("body", "a")] != "listed (why a)" or \
            "3 forms, 2 listed" not in words[("body", "b")] or "not in" not in words[("body", "d")]:
        bad.append("the known list's words: %s, new %s, gone %s" % (words, new, gone))
    if link.names_against_known({}, known, whole=False)[2]:
        bad.append("a listed name said to be gone from a link of a part of the files")
    listed = link.read_names_known(("body", "signature", "global"))
    if not listed or not all(why and forms > 1 for forms, why in listed.values()):
        bad.append("%s: %s" % (link.NAMES_KNOWN_FILE, listed))
    # which link gets the list of bodies: the reason, and an empty list, where it is not made
    objects = {}
    for name, text in sorted(NAMES_SOURCES.items()):
        (ndir / (name + ".cpp")).write_text(text)
        p = link.run(compile_cmd + ["-c", "-o", rel(ndir / (name + ".o")), rel(ndir / (name + ".cpp"))])
        if p.returncode != 0:
            print("FAIL names: the %s file does not compile: %s" % (name, p.stderr[-600:]))
            return 1
        objects[rel(ndir / (name + ".o"))] = ndir / (name + ".o")
    pairs = list(objects.items())
    tables = dict((k, link.read_symbols(p)) for k, p in pairs)
    src = dict((k, k[:-2] + ".cpp") for k in objects)
    for opt, ms in ((None, ms_names), ("2", ms_names)):
        line, fresh = link.body_report(argparse.Namespace(game_opt=opt), ndir, pairs, tables, src, (), ms, False)
        rows = (ndir / "bodies.tsv").read_text().splitlines()[1:]
        if opt or not ms:
            if "not looked for" not in line or rows or fresh:
                bad.append("bodies.tsv where it is not made (%s, Microsoft names %s): %r, %d rows" % (
                    opt, ms, line, len(rows)))
        elif len(rows) != len(fresh) or not all("new: not in" in r for r in rows):
            bad.append("bodies.tsv: %d rows, %d new: %r" % (len(rows), len(fresh), line))
    if not ms_names:
        if bad:
            print("FAIL names: " + "; ".join(bad))
            return 1
        print("ok   names: the known list's words (new, more forms, gone); the bodies are not compared in this "
              "Linux-named link, and its list says why")
        return 0
    rows, shared = link.body_rows(pairs, tables)
    got = dict((re.sub(r"^\?\??_?7?(\w+?)@.*$", r"\1", r[0]), r) for r in rows)
    want = {"port_test_constant": 2, "port_test_text": 2, "port_test_deep": 2, "port_test_own": 2,
            "s_port_test_table": 2, "port_test_strong": 2}
    if dict((n, len(r[2])) for n, r in got.items()) != want:
        bad.append("the bodies listed: %s, expected %s" % (dict((n, len(r[2])) for n, r in got.items()), want))
    else:
        first, second = pairs[0][0], pairs[1][0]
        if got["s_port_test_table"][1] != "data" or got["port_test_deep"][1] != "code" or \
                got["port_test_constant"][3] != first or got["port_test_strong"][3] != second:
            bad.append("kinds and the one kept: %s" % [(n, r[1], r[3]) for n, r in sorted(got.items())])
    # a port file's own fallback beside the strong definition: not listed
    if any("port_test_strong" in r[0] for r in link.body_rows(pairs, tables, (pairs[2][0],))[0]):
        bad.append("a port file's weak fallback is listed")
    # texts and constants in a C object's pools: held by what they say, not by where they lie
    pool = []
    for i, defines in enumerate(NAMES_C_DEFINES):
        c, o = ndir / ("pool%d.c" % i), ndir / ("pool%d.o" % i)
        c.write_text(defines + NAMES_C)
        p = link.run(["clang", "--target=i686-linux-gnu", "-O1", "-msse2", "-mfpmath=sse", "-fshort-wchar", "-c", "-o",
                      rel(o), rel(c)])
        if p.returncode != 0:
            bad.append("a C file does not compile: " + p.stderr[-300:])
        pool.append((rel(o), o))
    if all(o.exists() for _, o in pool):
        sections = link.run(["readelf", "-SW"] + [k for k, _ in pool]).stdout
        crows, cshared = link.body_rows(pool, dict((k, link.read_symbols(o)) for k, o in pool))
        cwant = ["port_test_c_number", "port_test_c_text", "port_test_c_wide"]
        if [r[0] for r in crows] != cwant or cshared != 6 or \
                not all(w in sections for w in (".rodata.str1", ".rodata.str2", ".rodata.cst")):
            bad.append("the C files' texts and constants: %s of %d listed, expected %s" % (
                [r[0] for r in crows], cshared, cwant))
    # what the linker keeps: the first object's
    (ndir / "main.c").write_text(NAMES_MAIN)
    keys = [k for k, _ in pairs] + [rel(ndir / "main.o")]
    p = link.run(["clang", "--target=i686-linux-gnu", "-c", "-o", keys[-1], rel(ndir / "main.c")])
    answers = []
    if p.returncode == 0:
        both = [p for _, p in pairs] + [ndir / "main.o"]
        for order in ((0, 1, 2, 3), (1, 0, 2, 3)):
            named = dict((k, link.read_symbols(ROOT / k)) for k in keys)
            copies, _ = link.rename_objects([both[i] for i in order], [keys[i] for i in order], named,
                                            link.link_name_map(named)[0], ndir / "link-objects", 1)
            image = ndir / "names.elf"
            p = link.run(drv + ["-no-pie", "-o", rel(image)] + [rel(c) for c in copies] + [
                "-Wl,--unresolved-symbols=ignore-all"])
            kept = [r for r in link.body_rows([pairs[i] for i in order[:3]], tables)[0] if "constant" in r[0]]
            answers.append((link.run([str(image)]).stdout.strip() if p.returncode == 0 else p.stderr[-300:],
                            kept[0][3] == keys[order[0]] if kept else None))
    if answers != [("1001", True), ("2001", True)]:
        bad.append("the one the linker keeps, with either file first: %s %s" % (answers, p.stderr[-300:]))
    # the names' signatures, and the globals' sizes
    commands = [(src[k], list(compile_cmd)) for k in objects]
    found, note = link.reach_rows(commands, ndir, 2)
    listed_rows = (ndir / link.NAMES_FOUND_FILE).read_text().splitlines()[1:] if found is not None else [note]
    sig = dict((re.sub(r"^\??(\w+?)@.*$", r"\1", r.split("\t")[1]), r.split("\t")) for r in listed_rows if "\t" in r)
    want_sig = {"port_test_result": ("sret 1", "sret 4"), "port_test_kept": ("i64", "sret 8"),
                "port_test_given": ("(i32, i32 inreg)", "(i32, i32, i32 inreg)"),
                "port_test_long": ("8 bytes", "12 bytes")}
    if set(sig) != set(want_sig) or any(a not in sig[n][3] or b not in sig[n][4] for n, (a, b) in want_sig.items()
                                        if n in sig):
        bad.append("the signatures listed: %s, expected %s" % (listed_rows, want_sig))
    line, fresh = link.signature_report(ndir, False)
    if len(fresh) != len(want_sig) or (ndir / link.NAMES_FOUND_FILE).exists() or \
            len((ndir / "signatures.tsv").read_text().splitlines()) != 1 + len(want_sig):
        bad.append("signatures.tsv: %r, new %s" % (line, fresh))
    if bad:
        print("FAIL names: " + "; ".join(bad))
        return 1
    print("ok   names: of %d names the files share, the %d they define differently listed (%s) with the one the "
          "linker keeps (the program answers 1001 or 2001 by the order of the files); by their callers: %s; none of "
          "the names that agree" % (shared, len(want), ", ".join(sorted(want)), ", ".join(
              "%s %s for %s" % (n, b, a) for n, (a, b) in sorted(want_sig.items()))))
    return 0


# Names inside another object (port/link/inside.py): a file that defines and
# writes records, a file that defines names at addresses inside them, and one
# that reads both. The addresses are no game object's.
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
# a header that names fields of a record with no address in its own name; it
# needs the record's type from the file that includes it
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
INSIDE_NAMES = """
long g_600c0c;
long g_600004;
float g_600008[4];
extern long g_600018;                                   // no file defines it
bool g_600103 = false;
long g_600204 = 2;
#ifdef PORT_TEST_TABLE
__attribute__((aligned(16)))
#endif
long g_600304[4] = { 0, 11, 0, 0 };
#ifndef PORT_TEST_NO_LAST
long g_600308 = 11;
#endif
char g_600408;
long g_600520[16];
#ifdef PORT_TEST_WRONG_CONSTANT
extern const long g_600604 = 3;
#else
extern const long g_600604 = 2;
#endif
long g_600b04[4] = { 0, 0, 0, 8 };                      // its own start value reaches the next name
long g_600b0c;
extern "C" { long g_600704; }
long g_600904 = 6;
#ifdef PORT_TEST_WRONG_NUMBER
long g_600a0c = 6;
#endif
#ifdef PORT_TEST_WRONG_ADDRESS
long *g_600a04 = g_600520;
#endif
#ifdef PORT_TEST_WRONG_OWN
static long g_600a08; long port_test_inside_own() { return g_600a08++; }
#endif
#ifdef PORT_TEST_WRONG_PLACE
__attribute__((aligned(16))) long g_600a04[3];
#endif
#ifdef PORT_TEST_TABLE_WHOLE
void port_test_inside_whole() { __asm__("movaps %%xmm0, %0" : "=m"(g_600304)); }
#endif
#ifdef PORT_TEST_TABLE_THROUGH
void port_test_inside_through(long *p) { __asm__("movaps %%xmm0, (%0)" : : "a"(p) : "memory"); }
#endif
void *port_test_inside_table();
long port_test_inside_read(long which)
{
	switch (which)
	{
	case 0: return g_600004 == 41;
	case 1: return g_600008[2] == 2.5f;
	case 2: return g_600018 == 43;
	case 3: return g_600103;
	case 4: return g_600204 == 2;
	case 5: return g_600704 == 44;
	case 6: return g_600304[1] == 11;
	case 7: return g_600904 == 6;
	case 10: return g_600c0c == 47;
	case 9: return g_600b04[0] == 1 && &g_600b0c == (long *)port_test_inside_table() + 3 &&
		((long *)port_test_inside_table())[4] == 8;
	}
	return 0;
}
void port_test_inside_set() { g_600204 = 20; g_600308 = 30; g_600904 = 60; g_600408 = 9; g_600520[0] = 9; }
"""
# a file of the port's that gives a name inside a record a weak definition of
# its own, so that a program of its tests links without the game's file (as
# port/graphics/graphics_level.c does); it reads the name, and keeps its address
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


# two made-up files for port/link/past.py (check_past): places in the
# variables they name, at their ends, past them and before them, in code and
# in start values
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
    """The places past a variable's end (port/link/past.py): the
    made-up files' four are listed, each with its distance and its file; the
    same files with every place in its variable give none; a place in a
    variable no object defines is not judged, nor what the code of one of
    the port's C files names (they are optimised); an object that cannot be
    read is said. The number of failures (0 or 1)."""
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
        print("FAIL past: %s" % "; ".join(bad)[:1500])
        return 1
    print("ok   past: a place past a variable's end or before its start is listed with its file, in code and in a start "
          "value; places in their variables, in one no object defines and in an optimised file's code are not")
    return 0


def check_inside(link, probe, compile_cmd, out, drv, ms_names):
    """The names inside another object (port/link/inside.py): the
    made-up program linked with the names apart reads zeros through them
    (the fault), and with the names joined what the records' file wrote; each
    name's verdict; what cannot be joined, in words; the known list's part;
    and with the port's compiler the same in a Windows image, by its map and
    its bytes; both once more with a file that gives one of the names a weak
    definition of its own. The number of failures (0 or 1)."""
    idir = out / "inside"
    if idir.exists():
        shutil.rmtree(idir)
    idir.mkdir(parents=True)
    inside, bad = link.load_inside(), []

    def rel(p):
        return os.path.relpath(p, ROOT)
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
        return tables, link.inside_plan(inside, tables, index, False, known, fields()[0])[0]

    def fields(defines=(), reuse=False):
        """The made-up header's record, by its fields' names."""
        return link.inside_fields(inside, [rel(idir / "port_test_fields.h")] + [rel(idir / (n + ".cpp")) for n in texts],
                                  list(compile_cmd) + list(defines), idir / "fields", 1, reuse)

    def answer(objects, tables, rows, name):
        """What the program says, linked with the rows joined (None: apart)."""
        names, unlink = link.link_name_map(tables) if ms_names else ({}, {})
        keys = list(objects)
        copies = link.rename_objects(list(objects.values()), keys, tables, names, idir / "link-objects", 1)[0] \
            if names else list(objects.values())
        if rows is not None:
            copies = link.inside_join(inside, rows, keys, copies, idir / "joined", lambda n: names.get(n, n))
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
            link._STATES.clear()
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
            line = " ".join(link.inside_lines(inside, failing, []))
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
                "THAT DIFFER: g_600604 in g_600600" not in link.inside_lines(inside, other, [])[0]:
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
                    copy = link.inside_join(inside, [r._replace(align=64)], list(made), list(made.values()),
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
        tools = probe.windows_tools() if ms_names and probe is not None else None
        if tools:
            ns = argparse.Namespace(compiler="clang", target="msvc", std=None, cc=None, host_headers=False,
                                    game_build=False, no_game_build=False, game_opt=None, define=[], flag=[],
                                    port_flags=False, ms_native=False)
            wcmd = [c for c in link.game_command(ns, probe)[0] if c != "-fsyntax-only"]

            def windows_rows(rows, objects, coff):
                """The rows with the Windows objects in the ELF ones' places."""
                other = dict(zip(objects, coff))
                return [r._replace(homes=tuple(other[k] for k in r.homes), record_home=other[r.record_home])
                        for r in inside.to_join(rows)]

            def windows_image(rows, coff, name):
                """The image linked with the rows joined: (its path, {name: address}, the rows' names off their
                places, the linker's words)."""
                paths = link.inside_join(inside, rows, list(coff), list(coff.values()), idir / "windows",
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
        print("FAIL inside: " + "; ".join(bad)[:1800])
        return 1
    print("ok   inside: %d names at addresses inside another object: linked apart, the program reads %r; with the %d "
          "that lie in a record joined, %r; start values carried; a too long array, an overlapped object and a constant "
          "left apart; four that cannot be joined said; a table's alignment asked for only where its file's code needs it; the known list held to; a record with no address found by three of its "
          "fields' names, one of them elsewhere said, and the answers kept with --reuse until the command or a file "
          "is another; a name the port defines weakly takes the record's place%s" % (
              len(INSIDE_WANTED), before, sum(1 for w in INSIDE_WANTED.values() if w[0] == "joined"), after,
              "; the same places, start values and weak name in a Windows image" if tools else ""))
    return 0


def check_refused(link, compile_cmd, out, compiler):
    """game_compile: a file its compiler refuses is not tried
    again with --reuse until its source, a header or the command changes,
    unless the failure was not the source's; and debug_types' rows from the
    record. The number of failures (0 or 1)."""
    rdir = out / "refused"
    if rdir.exists():
        shutil.rmtree(rdir)
    (rdir / "obj").mkdir(parents=True)
    bad = []
    files = {"wrong.cpp": "int port_test_wrong(void) { return port_test_no_such_name; }\n",
             "header.cpp": '#include "port_test_no_such_header.h"\nint port_test_header(void) { return 1; }\n',
             "right.cpp": "int port_test_right_one(void) { return 1; }\nint port_test_number = 5;\n"}
    for name, text in files.items():
        (rdir / name).write_text(text)
    names = [os.path.relpath(rdir / n, ROOT) for n in files]
    syntax = [c for c in compile_cmd] + ["-fsyntax-only"]
    ran = []
    real, headers = link.run, link.headers_state

    def counted(cmd, **kw):
        ran.append(cmd[-1])
        return real(cmd, **kw)

    def build(reuse=True, extra=(), header="headers"):
        link._STATES.clear()
        del ran[:]
        link.run, link.headers_state = counted, lambda root=None: header
        try:
            keep, one = link.game_compile(rdir / "obj", syntax, list(compile_cmd) + list(extra), reuse)
            rows = list(link.kept_or_built(names, keep, one, 2))
        finally:
            link.run, link.headers_state = real, headers
        return rows, [n for n in files if any(r.endswith(n) for r in ran)]
    try:
        first, tried = build()
        if [r["status"] for r in first] != ["probe", "probe", "built"] or tried != list(files):
            bad.append("the first link: %s, tried %s" % ([r["status"] for r in first], tried))
        again, tried = build()
        if tried != ["header.cpp"] or [r["status"] for r in again] != ["probe", "probe", "built"] or \
                again[0].get("log") != first[0].get("log") or "port_test_no_such_name" not in again[0].get("log", "") or \
                not again[0].get("reused") or again[1].get("reused"):
            bad.append("a relink tried %s (expected header.cpp alone): %s" % (tried, again))
        for what, kw, want in (("without --reuse", {"reuse": False}, list(files)),
                               ("with another flag", {"extra": ["-DPORT_TEST_REFUSED=1"]}, list(files)),
                               ("with the first command", {}, list(files)),
                               ("with another header", {"header": "other headers"}, list(files)),
                               ("with the first headers", {}, list(files))):
            rows, tried = build(**kw)
            if tried != want:
                bad.append("%s: tried %s, expected %s" % (what, tried, want))
        (rdir / "wrong.cpp").write_text("int port_test_wrong(void) { return 0; }\n")
        os.utime(rdir / "wrong.cpp", (10 ** 9, 10 ** 9))      # an old date: its text counts
        rows, tried = build()
        if tried != ["wrong.cpp", "header.cpp"] or rows[0]["status"] != "built":
            bad.append("once its source is mended: tried %s, %s" % (tried, rows[0]))
    finally:
        link._STATES.clear()
    # what is not the source's: never taken as the answer
    place = "%s:1:5: error: port_test\n" % names[0]
    for code, log, want in ((1, place, True), (4, place, False), (-9, place, False), (1, "no place\n", False),
                            (1, "gone.cpp:1:5: error: port_test\n", False),
                            (1, place + "g++: fatal error: Killed signal terminated program cc1plus\n", False),
                            (1, place + "cc1plus: out of memory allocating 64 bytes\n", False),
                            (1, place + "/usr/bin/clang++-18: error: unable to execute command: Killed\n", False),
                            (1, place + "x.cpp:9:1: internal compiler error: Segmentation fault\n", False),
                            (1, place + "x.cpp:2:10: fatal error: a.h: No such file or directory\n", False)):
        for codes, logs in (((code, 1), (log, place)), ((1, code), (place, log))):
            if link.refused_for_source(codes, logs) != want:
                bad.append("refused_for_source(%s, %r) is not %s" % (codes, logs, want))
    if link.refused_before("cmd\n" + place + link.PROBE_LINE + "cmd\n" + place) is not None:
        bad.append("a log with no word that the source was refused is taken as the answer")
    said = ""
    dump = link.find_tool("llvm-dwarfdump")
    if compiler == "gcc" and dump:
        (rdir / "dbg").mkdir()
        makes = []
        for reuse in (True, True, False):
            link._STATES.clear()
            del ran[:]
            link.run, link.headers_state = counted, lambda root=None: "headers"
            try:
                got = list(link.debug_types(names[2:], list(compile_cmd), rdir / "dbg", rdir, dump, 2, reuse))
            finally:
                link.run, link.headers_state = real, headers
            makes.append((got, len(ran)))
        link._STATES.clear()
        if [n for _, n in makes] != [2, 0, 2] or makes[0][0] != makes[1][0] or \
                [v[:3] for v in makes[0][0][0][1]] != [("port_test_number", "int", 4)]:
            bad.append("the types from the record: %s" % makes)
        said = "; the debug information's types the same from the record"
    shutil.rmtree(rdir)
    if bad:
        print("FAIL refused: " + "; ".join(bad))
        return 1
    print("ok   refused: a file the compiler refuses is not tried again until its source, a header or the command "
          "changes, its errors the first try's; one that lacks a header, or whose compiler was killed, found no room "
          "or failed itself, always is%s" % said)
    return 0


# an object with a symbol of each kind read_symbols tells apart
SYMBOLS_SOURCE = r"""
extern "C" {
int port_test_common[3];
int port_test_data = 5;
static int port_test_static_data = 6;
static int port_test_static_bss;
extern const int port_test_constant;
const int port_test_constant = 7;
extern int port_test_missing(int);
extern int port_test_missing_weak(int) __attribute__((weak));
int port_test_weak_variable __attribute__((weak)) = 3;
int port_test_weak(int a) __attribute__((weak));
int port_test_weak(int a) { return a; }
static int __attribute__((noinline)) port_test_local(int a)
{ return a + port_test_static_data++ + port_test_static_bss++; }
int port_test_function(int a) { return port_test_local(a) + port_test_missing(a) + (port_test_missing_weak ? 1 : 0); }
__thread int port_test_thread = 1;
int port_test_in_section __attribute__((section(".port_test_rows"), used)) = 9;
}
template <int N> struct s_port_test { static int value; int __attribute__((noinline)) get() { return value + N; } };
template <int N> int s_port_test<N>::value = N;
int port_test_use(void) { s_port_test<4> t; return t.get(); }
"""


# the runtime's mapping stood in for: d:\\maps in the setting's folder, else
# in $PORT_TEST_ROOT/d, its name found without regard to case
DATA_HOST = """\
/* generated by port/link/link_test.py: a program of port/link/data_folder.c
   alone. Its drive mapping knows the maps folder and no more; its clock,
   with PORT_TEST_SLOW, goes on that many seconds at each reading */
#ifdef _WIN32
#include "port/runtime/host_windows.h"
#else
#define _GNU_SOURCE
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include <unistd.h>
int __real_clock_gettime(clockid_t clock, struct timespec *now);
int __wrap_clock_gettime(clockid_t clock, struct timespec *now)
{
	static int readings;
	int status = __real_clock_gettime(clock, now);
	if (getenv("PORT_TEST_SLOW"))
		now->tv_sec = 1000 + readings++ * atoi(getenv("PORT_TEST_SLOW"));
	return status;
}
#endif
#include "port/runtime/host_paths.h"
int PORT_HOST_CALL port_host_path(const char *console_path, char *host_path, size_t size)
{
	const char *folder = getenv("HALO2_PORT_DRIVE_D");
	const char *root = getenv("PORT_TEST_ROOT");
	char drive[4096];
	struct dirent *entry;
	DIR *directory;
	if (strcmp(console_path, "d:\\\\maps") != 0)
		return -1;
	snprintf(drive, sizeof(drive), "%s%s", folder && *folder ? folder : root ? root : "",
		folder && *folder ? "" : "/d");
	snprintf(host_path, size, "%s/maps", drive);
	if ((directory = opendir(drive)) != NULL)
	{
		while ((entry = readdir(directory)) != NULL)
			if (strcasecmp(entry->d_name, "maps") == 0)
				snprintf(host_path, size, "%s/%s", drive, entry->d_name);
		closedir(directory);
	}
	return 0;
}
/* port/library/startup.c's answer: why it has no start-up values */
int port_startup_values_missing(void);
int port_startup_values_missing(void)
{
	const char *why = getenv("PORT_TEST_VALUES");
	return why ? atoi(why) : 0;
}
int main(void)
{
	printf("main ran\\n");
#ifndef _WIN32
	fflush(stdout);
	if (getenv("PORT_TEST_WAIT"))
		sleep(3);
#endif
	return 0;
}
"""


class TimedOutput(object):
    """Standard output for a while: each text written, and when."""

    encoding = "utf-8"

    def __init__(self):
        self.said = []

    def write(self, text):
        if text.strip():
            self.said.append((time.monotonic(), text))
        return len(text)

    def flush(self):
        pass


def said_while(call):
    """(what call returned, [(seconds before its end, text)] of what it
    printed)."""
    before, sys.stdout = sys.stdout, TimedOutput()
    try:
        got = call()
        said, end = sys.stdout.said, time.monotonic()
    finally:
        sys.stdout = before
    return got, [(end - at, text) for at, text in said]


def data_lines_at_once(link, image, folder, env, ddir):
    """The program's lines on the game's data, printed while the run goes:
    the Linux run's from its pipe, a Windows run's from the
    file its standard error goes to. [what is wrong]."""
    wrong = []
    wanted = "port link: game data: a.map is cut short: 2108 of its 2148 bytes are there. Copy it again."
    run_env = dict(env, HALO2_PORT_DRIVE_D=str(folder), PORT_TEST_WAIT="1")
    kept = dict(link.ENV)
    link.ENV.clear()
    try:
        got, said = said_while(lambda: link.run_image(image, ddir, 30, env=run_env, stamps=[]))
    finally:
        link.ENV.update(kept)
    if got[0] != 0 or [text for _, text in said] != [wanted] or said[0][0] < 1.5 or wanted not in got[2]:
        wrong.append("the run's line as it comes: exit %s, printed (seconds before the end) %s" % (got[0], said))
    errors = ddir / "windows-stderr.txt"
    script = "printf 'port runtime: x\\nport link: game data: first \\320\\264.\\r\\nport link: game da' >&2; sleep 1; " \
        "printf 'ta: second.\\r\\nport link: pad: y\\nport link: game data: no end' >&2; sleep 3; exit 4"
    with open(errors, "wb") as f:
        got, said = said_while(lambda: link.windows_wait(
            ["sh", "-c", script], str(ddir), dict(os.environ), subprocess.DEVNULL, f, None,
            link.FileLines(errors, link.say_data_line)))
    if got != (4, None) or [text for _, text in said] != ["port link: game data: first \u0434.",
                                                          "port link: game data: second."] or \
            said[1][0] < 1.5 or said[0][0] - said[1][0] < 0.4:
        wrong.append("a Windows run's lines as they come: %s, printed (seconds before the end) %s" % (got, said))
    return wrong


PLAY_PAGE = """for /f "tokens=2 delims=:." %%P in ('chcp') do set "PAGE=%%P\""""


def demo_refusals(demo, path, ddir, env):
    """demo.py --data on folders no run starts with, and on one whose maps
    folder is named in capitals. [what is wrong]."""
    if not hasattr(demo, "data_refused"):
        return ["demo.py does not say why it refuses a folder"]
    wrong = []
    for name in ("bare", "disc", "shut", "capitals/MAPS"):
        (ddir / name).mkdir(parents=True)
    (ddir / "disc" / "a.map").write_text("")
    (ddir / "file").write_text("")
    (ddir / "shut").chmod(0)
    must = "must name the folder that holds the game's maps folder"
    cases = [(None, must), ("", must), (ddir / "data", None), (ddir / "capitals", None),
             (ddir / "nowhere", "there is no folder"), (ddir / "file", "is a file, not a folder"),
             (ddir / "bare", "there is no maps folder in"), (ddir / "data" / "maps", "is the maps folder itself"),
             (ddir / "disc", "is the maps folder itself"),
             ('"%s"' % (ddir / "data"), "has a quotation mark or a space")]
    if os.getuid():
        cases.append((ddir / "shut", "may not be opened"))
    for data, wanted in cases:
        said = demo.data_refused(None if data is None else str(data))
        if (said is None) != (wanted is None) or wanted and wanted not in said:
            wrong.append("demo.py on %s: %r" % (data, said))
    (ddir / "shut").chmod(0o755)
    for data, status, wanted in ((ddir / "capitals", 0, ""), (ddir / "disc", 2, "is the maps folder itself")):
        q = subprocess.run([sys.executable, str(path), "--dry-run", "--driver", "dummy", "--data", str(data)],
                           capture_output=True, text=True, env=env)
        if q.returncode != status or wanted not in q.stderr:
            wrong.append("demo.py --data %s: exit %d, %r" % (data, q.returncode, q.stderr[-200:]))
    return wrong


def check_version_resource(link):
    """the details a Windows build with a name shows (port/link/version_resource.py),
    loaded as the link loads them and read back block by block: every length
    must fit in the one around it. The number of failures (0 or 1)."""
    import struct
    data = link.load_version_resource().version_info("test build 12", "game.exe")
    fails, seen = [], {}

    def walk(at, end, path):
        while at + 6 < end:
            size, value, text = struct.unpack_from("<HHH", data, at)
            key_end = at + 6
            while data[key_end:key_end + 2] != b"\0\0":
                key_end += 2
            key, body = data[at + 6:key_end].decode("utf-16-le"), (key_end + 2 + 3) & ~3
            if size < 6 or at + size > end:
                return fails.append("%s: %d bytes at %d, past the end %d" % (path + key, size, at, end))
            value *= 2 if text else 1
            seen[path + key] = data[body:body + value]
            walk((body + value + 3) & ~3, at + size, path + key + "/")
            at = (at + size + 3) & ~3

    walk(0, len(data), "")
    names = "VS_VERSION_INFO/StringFileInfo/040904b0/"
    texts = {k[len(names):]: v.decode("utf-16-le").rstrip("\0") for k, v in seen.items() if k.startswith(names)}
    fixed = struct.unpack("<4I", seen.get("VS_VERSION_INFO", b"").ljust(16, b"\0")[:16])
    if (texts.get("ProductVersion"), texts.get("OriginalFilename")) != ("test build 12", "game.exe"):
        fails.append("the texts are %s" % texts)
    if fixed[0] != 0xFEEF04BD or fixed[2] != 12:
        fails.append("the numbers are %s" % (fixed,))
    if seen.get("VS_VERSION_INFO/VarFileInfo/Translation") != struct.pack("<HH", 0x409, 1200):
        fails.append("the language is not named")
    print("%s version details: a Windows build's name, read back from the resource%s" %
          ("FAIL" if fails else "ok  ", ": " + "; ".join(fails) if fails else ""))
    return 1 if fails else 0


def check_player_command(link, out):
    """port/window/demo.py, the player's one command: it asks
    the link for the optimised build, and for the plain one with
    --unoptimised, an option given after -- being the last; and it, the
    start file it writes for a Windows PC, link.py and the program have the
    same words for a line on the game's data; and the start file shows the
    program's lines in the letters they are written in. The
    number of failures (0 or 1)."""
    path = ROOT / "port" / "window" / "demo.py"
    if not path.exists() or "--unoptimised" not in path.read_text() or not hasattr(link, "DATA_LINE_START"):
        print("ok   player: skipped (this tree's demo.py builds as the link does)")
        return 0
    ddir = out / "player"
    shutil.rmtree(ddir, ignore_errors=True)
    (ddir / "data" / "maps").mkdir(parents=True)
    env = test_settings.fresh()
    wrong = []
    here = ["--data", str(ddir / "data"), "--driver", "dummy", "--graphics", "software"]
    asked = [(kind, words, levels) for kind in (here, ["--windows-folder", str(ddir / "folder")])
             for words, levels in (([], ("2", "3")), (["--unoptimised"], (None, None)),
                                   (["--", "--game-opt", "1"], ("1", "3")),
                                   (["--unoptimised", "--", "--port-opt=2"], (None, "2")))]

    def dry_run(case):
        return subprocess.run([sys.executable, "-B", str(path), "--dry-run"] + case[0] + case[1], capture_output=True,
                              text=True, env=env, cwd=str(ROOT), timeout=120)
    with concurrent.futures.ThreadPoolExecutor(4) as pool:
        answers = list(pool.map(dry_run, asked))
    for (kind, words, levels), q in zip(asked, answers):
        line = next((x for x in q.stdout.splitlines() if x.startswith("  command: ")), "")
        got = []
        for option in ("--game-opt", "--port-opt"):
            found = re.findall(r" %s[ =](\S+)" % option, line)
            got.append(found[-1] if found else None)
        if q.returncode != 0 or not line or tuple(got) != levels or ("--windows " in line) != (kind is not here):
            wrong.append("%s: exit %s, levels %s, not %s (%s)" % (" ".join(kind[:1] + words), q.returncode, got,
                                                                 list(levels), q.stderr[-200:]))
    if (ddir / "folder").exists():
        wrong.append("the dry run made the folder")
    spec = importlib.util.spec_from_file_location("port_link_test_demo", path)
    demo = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(demo)
    start, guide = demo.windows_texts({})
    words = link.DATA_LINE_START.decode("ascii")
    source = (ROOT / "port" / "link" / "data_folder.c").read_text()
    if demo.DATA_LINE != words or '#define PREFIX "%s"\n' % words not in source or \
            start.count('find.exe" "%s" < "%%HERE%%\\log.txt"' % words.strip()) != 4 or "@" in \
            start.replace("@echo off", "") or "@" in guide:
        wrong.append("the words of a line on the game's data differ")
    # the program's lines are UTF-8, a folder's name among them with any
    # letters: the console reads them so wherever one is shown, and has its
    # own page again after them
    lines = start.replace("\r\n", "\n").split("\n")
    shown = [i for i, line in enumerate(lines) if ("find.exe" in line and "> nul" not in line) or " type " in line]
    page = lines.index(PLAY_PAGE) if lines.count(PLAY_PAGE) == 1 else len(lines)
    on = [i for i, line in enumerate(lines) if line == "chcp 65001 > nul"]
    off = [i for i, line in enumerate(lines) if line == "if defined PAGE chcp %PAGE% > nul"]
    if not shown or not on or len(on) != len(off) or page > on[0] or \
            any(not any(a < i < b for a, b in zip(on, off)) for i in shown) or off[-1] != lines.index(":done") + 1:
        wrong.append("the start file does not have the console read the program's lines as UTF-8 and take its own page "
                     "again after them")
    # what is wrong with the data is said before the game starts
    image = [i for i, line in enumerate(lines) if line.startswith('"%HERE%\\' + demo.WINDOWS_PROGRAM)]
    order = [lines.index(line) if lines.count(line) == 1 else -1
             for line in ('set "HALO2_PORT_DATA_CHECK=1"', 'set "HALO2_PORT_DATA_CHECK="')]
    starts = [i for i, line in enumerate(lines) if line.startswith("echo The game starts;")]
    if len(image) != 2 or len(starts) != 1 or not order[0] < image[0] < order[1] < shown[0] < starts[0] < image[1] or \
            order[0] < 0:
        wrong.append("the start file does not say what is wrong with the data before it starts the game")
    wrong += demo_refusals(demo, path, ddir, env)
    shutil.rmtree(ddir, ignore_errors=True)
    if wrong:
        print("FAIL player: %s" % "; ".join(wrong))
        return 1
    print("ok   player: port/window/demo.py's command and its folder for a Windows PC ask for the optimised build, "
          "--unoptimised for the plain one, an option after -- counts; the four places that name a line on the game's "
          "data agree; the start file has the console read the program's lines as UTF-8, then its own page again, and "
          "says what is wrong with the data before the game starts; demo.py refuses a folder that is none, a file, "
          "shut, the maps folder itself or without one, each with its reason, and takes MAPS")
    return 0


DATA_BUILD = b"02.09.27.09809"       # the build of the game these sources are (g_game_state_build_version)


def data_map(path, extra=100, cut=None, version=8, head=b"daeh", foot=b"toof", build=DATA_BUILD, kind=0, length=None,
             name=b"level", empty=0):
    """A made-up map file: a header the game takes and extra bytes after it,
    the last empty of them 0; length: the header's own word for the file's
    length, when it is another."""
    data = head + struct.pack("<iI", version, 0x800 + extra if length is None else length)
    data = data.ljust(0x120, b"\0") + build.ljust(0x20, b"\0") + struct.pack("<h", kind)
    data = data.ljust(0x198, b"\0") + name.ljust(0x20, b"\0")
    data = data.ljust(0x7fc, b"\0") + foot + b"\1" * (extra - empty) + b"\0" * empty
    path.write_bytes(data if cut is None else data[:cut])


def data_font(path, version=0xf0000001):
    """A made-up font file: its version where the game reads it."""
    path.write_bytes(b"\0" * 0x200 + struct.pack("<I", version) + b"\1" * 60)


def data_folder(ddir, name, maps="maps", **words):
    """A whole made-up folder of the game's data in ddir: (it, its maps
    folder). words: data_map's, for every map."""
    maps = ddir / name / maps
    (maps / "fonts").mkdir(parents=True)
    for n, kind in (("MainMenu.map", 2), ("shared.map", 3), ("single_player_shared.map", 4), ("a.map", 1)):
        data_map(maps / n, kind=kind, **words)
    (maps / "fonts" / "font_table.txt").write_bytes(b"one-12\r\ntwo-13\r\none-12\r\n")
    (maps / "fonts" / "font_table_kor.txt").write_bytes(b"one-12\nkor_Three-9")
    for n in ("one-12", "Two-13", "kor_three-9"):
        data_font(maps / "fonts" / n)
    return ddir / name, maps


# what a line about the folder itself says to do, on each system: the start file first, then the setting
THE_FOLDER = "Start the game with %s and the folder of your own copy of the game, which has maps in it, and beside maps default.xbe " \
    "and bink, the films' folder (%s). Without %s, set HALO2_PORT_DRIVE_D to that folder."
LINUX_FOLDER = THE_FOLDER % ("play.sh", "sh play.sh FOLDER, in a terminal", "play.sh")
WINDOWS_FOLDER = THE_FOLDER % ("play.cmd", "drop that folder on play.cmd", "play.cmd")


def data_cases(ddir):
    """The folders of the data check, made in ddir: [(name, the setting
    (None: none), what each line must hold, in any order)]."""
    def one(name, change, wanted, setting=None, **words):
        whole, maps = data_folder(ddir, name, **words)
        change(maps)
        cases.append((name, setting(whole) if setting else whole, wanted))

    def fonts(name, change, wanted):
        one(name, lambda maps: change(maps / "fonts"), wanted)

    def bad_map(name, wanted, **words):
        one(name, lambda maps: data_map(maps / "a.map", **words), wanted)
    cases = []
    nothing = lambda maps: None
    # nothing wrong with these
    one("whole", nothing, [])
    one("upper", nothing, [], maps="MAPS")

    def longer(maps):
        with open(maps / "a.map", "ab") as f:
            f.write(b"\0" * 5000)
        (maps / "notes.txt").write_text("no map")
        (maps / "._a.map").write_text("a hidden file beside it")
        (maps / "fonts" / "notes.txt").write_text("no-such-font")
        (maps / "fonts" / "font_table.old").write_text("no-such-font")
        data_map(maps / "ends-in-3000-zeros.map", 9000, empty=3000)
        data_map(maps / "header-alone.map", 0)
        data_map(maps / "campaign.map", 100, kind=0)
    one("longer", longer, [])
    one("a name with spaces ", nothing, [])
    # the folder itself
    cases.append(("no setting", None, ["none. " + LINUX_FOLDER]))
    cases.append(("an empty setting", "", ["none. " + LINUX_FOLDER]))
    cases.append(("not there", ddir / "nowhere", ["there is no folder %s. %s" % (ddir / "nowhere", LINUX_FOLDER)]))
    (ddir / "file").write_text("no folder")
    cases.append(("a file", ddir / "file", ["%s is a file, not a folder. %s" % (ddir / "file", LINUX_FOLDER)]))
    (ddir / "bare").mkdir()
    cases.append(("no maps", ddir / "bare", ["there is no maps folder in %s. %s" % (ddir / "bare", LINUX_FOLDER)]))
    one("the maps folder", nothing, ["is the maps folder itself. Start the game with play.sh and the folder it is in (sh play.sh "
                                     "FOLDER, in a terminal). Without play.sh, set HALO2_PORT_DRIVE_D to that folder."],
        lambda whole: whole / "maps")
    one("the maps folder, no menus", lambda maps: (maps / "MainMenu.map").unlink(), ["is the maps folder itself"],
        lambda whole: whole / "MAPS", maps="MAPS")
    one("the maps folder, another name", lambda maps: (maps / "MainMenu.map").unlink(), ["is the maps folder itself"],
        lambda whole: whole / "disc", maps="disc")
    (ddir / "empty" / "maps").mkdir(parents=True)
    cases.append(("the maps folder, empty", str(ddir / "empty" / "maps") + "/", ["is the maps folder itself"]))
    cases.append(("empty", ddir / "empty", ["there is no map file in", "the fonts folder is missing from"]))
    (ddir / "maps-file").mkdir()
    (ddir / "maps-file" / "maps").write_text("a file")
    cases.append(("maps a file", ddir / "maps-file", ["is a file, not the folder of the game's maps"]))
    mark = "HALO2_PORT_DRIVE_D has a quotation mark or a space at an end of the folder's name: ["
    one("marks", nothing, [mark], lambda whole: '"%s"' % whole)
    one("a mark at the end", nothing, ["Take it off; %s is there." % (ddir / "a mark at the end")],
        lambda whole: '%s"' % whole)
    one("a space", nothing, [mark], lambda whole: "%s " % whole)
    (ddir / "both ").mkdir()
    one("both", nothing, [mark], lambda whole: "%s " % whole)
    one("a mark, nothing there", nothing, ["there is no folder "], lambda whole: '"%s-none"' % whole)
    # what is missing
    one("no menus", lambda maps: (maps / "MainMenu.map").unlink(), ["mainmenu.map is missing from"])
    one("\u0434\u0430\u043d\u043d\u044b\u0435", lambda maps: (maps / "MainMenu.map").unlink(),
        ["mainmenu.map is missing from " + str(ddir / "\u0434\u0430\u043d\u043d\u044b\u0435")])
    one("no level", lambda maps: (maps / "a.map").unlink(), ["there is no level's map in "])
    # the maps
    another = b"11081.07.04.30.0934.main"
    one("another build", nothing, [" and others) are of another build of the game (%s): " % another.decode()],
        build=another)
    bad_map("one of another build", ["a.map is of another build of the game (02.01.07.4998): this program loads only "
                                     "the maps of build 02.09.27.09809"], build=b"02.01.07.4998")
    bad_map("no build", ["a.map is no map file of this game, or a damaged one"], build=b"\x07\x08")
    bad_map("a build of letters", ["a.map is no map file of this game, or a damaged one"], build=b"unknown")
    bad_map("cut", ["a.map is cut short: 2108 of its 2148 bytes are there. Copy it again."], cut=0x800 + 60)
    bad_map("short", ["a.map is cut short: it has only 1000 bytes"], cut=1000)
    bad_map("its end empty", ["a.map is not whole: it has its length, but its end is empty"], extra=20000, empty=15000)
    bad_map("empty behind its header", ["a.map is not whole"], extra=100, empty=100)

    def kinds(maps):
        data_map(maps / "a.map", version=7)
        data_map(maps / "b.map", foot=b"none")
        data_map(maps / "c.map", head=b"none")
        data_map(maps / "d.map", kind=9)
        data_map(maps / "e.map", name=b"x" * 32)
    one("another kind", kinds, ["%s.map is no map file of this game" % n for n in "abcde"])

    def lengths(maps):
        data_map(maps / "a.map", length=0x7fffffff)
        data_map(maps / "b.map", length=0x20800200, kind=4)
        data_map(maps / "c.map", length=0x5000200, kind=1)
        data_map(maps / "d.map", length=0x400)
        data_map(maps / "e.map", length=0x80000900)
    one("lengths no map has", lengths, ["%s.map is no map file of this game, or a damaged one" % n for n in "abcde"])

    def many(maps):
        for name in ["MainMenu.map"] + ["m%02d.map" % i for i in range(40)]:
            data_map(maps / name, cut=0)
    one("many", many, ["MainMenu.map is cut short: it has only 0 bytes"] + ["is cut short: it has only 0 bytes"] * 7 +
        ["and 33 more map files like these"])
    one("a folder named as a map", lambda maps: (maps / "b.map").mkdir(), ["b.map is no file. Copy it again."])
    # the fonts
    one("no fonts", lambda maps: shutil.rmtree(maps / "fonts"), ["the fonts folder is missing from"])

    def emptied(f):
        shutil.rmtree(f)
        f.mkdir()
    fonts("fonts empty", emptied, ["is empty: the game has no text without its fonts"])

    def filed(f):
        shutil.rmtree(f)
        f.write_text("a file")
    fonts("fonts a file", filed, ["is a file, not the folder of the game's fonts"])
    fonts("a font missing", lambda f: (f / "Two-13").unlink(),
          ["the font two-13, which font_table.txt names, is missing"])
    fonts("a font cut short", lambda f: (f / "Two-13").write_bytes(b"\0" * 100), ["the font two-13 in "])
    fonts("a font of zeros", lambda f: data_font(f / "one-12", 0), ["the font one-12 in "])
    fonts("no table", lambda f: (f / "font_table.txt").unlink(), ["font_table.txt is missing from"])
    fonts("an empty table", lambda f: (f / "font_table.txt").write_text(" \r\n"), ["font_table.txt names no font in"])

    def tables(f):
        for t in range(2):
            (f / ("font_table_%d.txt" % t)).write_text("".join("f%d-%d\n" % (t, i) for i in range(12)))
    fonts("many fonts missing", tables, ["is missing from"] * 8 + ["and 14 more fonts like these"])
    # a name of more than 1 KB, in the line whole
    deep = ddir / "long"
    for i in range(12):
        deep = deep / ("n" * 100)
    deep.mkdir(parents=True)
    cases.append(("a long name", deep, ["there is no maps folder in %s. %s" % (deep, LINUX_FOLDER)]))
    # what the account may not read (root may read everything)
    if os.getuid():
        right = "may not be opened: your account has no right to read it"
        shut = [("shut", lambda maps: maps.parent, [right]), ("maps shut", lambda maps: maps, [right]),
                ("fonts shut", lambda maps: maps / "fonts", [right]),
                ("a map shut", lambda maps: maps / "a.map", ["a.map cannot be read: Permission denied. Copy it"]),
                ("a font shut", lambda maps: maps / "fonts" / "Two-13", ["the font two-13 in "])]
        for name, which, wanted in shut:
            one(name, lambda maps: which(maps).chmod(0), wanted)
    return cases


def data_remove(ddir):
    """Deletes the data check's folders, those with no right to them too."""
    for dirpath, names, files in os.walk(ddir) if ddir.exists() else ():
        for n in names:
            os.chmod(os.path.join(dirpath, n), 0o755)
    shutil.rmtree(ddir, ignore_errors=True)


def data_names_agree(source):
    """What data_folder.c says of the game that the game's source says too:
    the build, the largest file of each type of map, the header's places,
    the fonts' version, and when the game gives a map up. [what differs]."""
    def text(name):
        return (ROOT / name).read_text(errors="replace")
    wrong = []
    ours = source.read_text()
    builds = re.search(r"g_version_compatibility_table\[(\d+)\] =\s*\{(.*?)\n\};", text("src/version_compatibility.cpp"), re.S)
    build = re.search(r'g_game_state_build_version\[\] = "([^"]+)"', text("src/version_compatibility.cpp"))
    said = re.search(r'game_build\[\] = "([^"]+)"', ours)
    if not builds or builds.group(1) != "1" or "g_game_state_build_version" not in builds.group(2) or not build or not said or \
            said.group(1) != build.group(1) or DATA_BUILD.decode() != build.group(1):
        wrong.append("the builds the game loads")
    sizes = dict((int(k), int(v, 16)) for k, v in re.findall(r"case (\d+):\s*result = (0x[0-9a-f]+);",
                                                             text("src/cache_file_size_limits.cpp")))
    said = re.search(r"largest\[\] = \{([^}]*)\}", ours)
    if not sizes or not said or [int(x, 16) for x in said.group(1).split(",")] != [sizes[k] for k in sorted(sizes)] or \
            sorted(sizes) != list(range(len(sizes))):
        wrong.append("the largest file of each type of map")
    verify = text("src/map_tags_and_load_progress.cpp")
    if "bool cache_header_verify(" not in verify or "header->version == 8)" not in verify or \
            "cache_header_verify" not in ours or "MAP_VERSION = 8," not in ours:
        wrong.append("the header's check")
    if "k_font_header_version 0xf0000001" not in text("src/font_loading.cpp") or \
            "FONT_VERSION 0xf0000001ul" not in ours:
        wrong.append("the fonts' version")
    # a map's shared files: their places in the header, and which file each one is (its slot is its type of map less 2)
    view = text("include/cache_copy_globals.h")
    places = [re.search(r"\b%s = (0x[0-9a-f]+)" % name, ours) for name in ("NEEDS_PLACE", "MADE_PLACE", "NEEDED_PLACE")]
    needs, made, times = [int(m.group(1), 16) if m else 0 for m in places]
    slots = re.findall(r"case (\d):\s*result = (\d);", text("src/cache_file_slots.cpp").split("cache_file_from_type")[0])
    named = re.findall(r'\{"(\w+)\.map", "', ours)
    kinds = dict(re.findall(r"\{(\d), \1, (0x[0-9a-f]+)\}", text("src/cache_file_slots.cpp")))
    if not re.search(r"0x%x - 0x[0-9a-f]+\];\s*bool dependencies_required\[3\];\s*byte \w+;\s*FILETIME source_time;\s*FILETIME "
                     r"dependency_times\[3\];" % needs, view) or (made, times) != (needs + 4, needs + 12) or \
            slots != [("0", "2"), ("1", "0"), ("2", "1")] or named != ["mainmenu", "shared", "single_player_shared"] or \
            [int(kinds.get(slot, "0"), 16) for _, slot in slots] != [sizes.get(kind) for kind in (2, 3, 4)]:
        wrong.append("the shared files a map goes with")
    tried = re.search(r"COPIES_TRIED (\d+)", text("port/link/start.cpp"))
    if not tried or "copy->state >= %s)" % tried.group(1) not in text("src/cache_copy_requests.cpp"):
        wrong.append("when the game gives a map up")
    return ["not as in the game's source: " + x for x in wrong]


def data_line_faults(link, wanted, status, stdout, stderr):
    """What is wrong with one start's lines: "" when each of wanted is in a
    line of its own, there is no other line, main ran and link.py's report
    has the words."""
    rows, words = link.data_words(stderr.decode("latin-1"))
    said = [row[2] for row in rows]
    left = list(said)
    for w in wanted:
        hit = next((x for x in left if w in x), None)
        if hit is not None:
            left.remove(hit)
        else:
            left.append("(not said: %s)" % w)
    if status != 0 or stdout.replace(b"\r", b"") != b"main ran\n" or left or \
            len(said) != stderr.count(b"\n") or any(row[0] != "data" or len(row) != 5 for row in rows) or \
            (words != "the game's data: " + " ".join(said) if said else words):
        return "exit %s, %s" % (status, left or stderr[-300:])
    return ""


# the runtime's calls for a line the player must see, stood in for: each
# says which it was
DATA_PLAYER = """\
/* generated by port/link/link_test.py: port/runtime/host_player.h's two calls */
#include <stdio.h>
#include "port/runtime/host_paths.h"
#include "port/runtime/host_player.h"
void PORT_HOST_CALL port_host_player_say(const char *prefix, const char *text)
{ fprintf(stderr, "SAY|%s|%s\\n", prefix, text); }
void PORT_HOST_CALL port_host_player_note(const char *prefix, const char *text)
{ fprintf(stderr, "NOTE|%s|%s\\n", prefix, text); }
"""

# the header's two declarations, for a tree without the runtime's file
DATA_PLAYER_HEADER = """\
/* generated by port/link/link_test.py */
void PORT_HOST_CALL port_host_player_say(const char *prefix, const char *text);
void PORT_HOST_CALL port_host_player_note(const char *prefix, const char *text);
"""


def data_player(link, base, cases, env, ddir):
    """data_folder.c beside the runtime's calls for the player,
    in a small tree of its own, since it asks for the header: with the
    calls the first line goes to the one with the message window, each
    other one to the one without, all with the speaker apart from the
    text; without them (the header there, player.c not linked) the lines
    go to the standard error whole. [what is wrong]."""
    tree = ddir / "player"
    for folder in ("port/link", "port/runtime"):
        (tree / folder).mkdir(parents=True)
    shutil.copy(ROOT / "port" / "link" / "data_folder.c", tree / "port" / "link")
    shutil.copy(ROOT / "port" / "runtime" / "host_paths.h", tree / "port" / "runtime")
    header = ROOT / "port" / "runtime" / "host_player.h"
    if header.exists():
        shutil.copy(header, tree / "port" / "runtime")
    else:
        (tree / "port" / "runtime" / "host_player.h").write_text(DATA_PLAYER_HEADER)
    (tree / "host.c").write_text(DATA_HOST)
    (tree / "player.c").write_text(DATA_PLAYER)
    wrong, several = [], 0
    for name, files in (("with", ["player.c"]), ("without", [])):
        image = tree / (name + ".elf")
        q = subprocess.run([f for f in base if f != "-c"] + ["-I.", "-Wl,--wrap=clock_gettime", "-o", image.name,
                           "port/link/data_folder.c", "host.c"] + files, cwd=str(tree), capture_output=True, text=True)
        if q.returncode != 0:
            return ["%s the calls for the player: %s" % (name, q.stderr[-400:])]
        for case, setting, wanted in cases:
            e = dict(env)
            if setting is not None:
                e["HALO2_PORT_DRIVE_D"] = str(setting)
            r = subprocess.run([str(image)], capture_output=True, env=e, timeout=30, stdin=subprocess.DEVNULL)
            text, lines = r.stderr, r.stderr.splitlines()
            if name == "with":
                parts = [line.split(b"|", 2) for line in lines]
                if any(len(p) != 3 or p[0] != (b"NOTE" if i else b"SAY") or p[1] != b"port link: "
                       for i, p in enumerate(parts)):
                    wrong.append("%s: %r" % (case, lines[:2]))
                    continue
                several += len(parts) > 1
                text = b"".join(p[1] + p[2] + b"\n" for p in parts)
            faults = data_line_faults(link, wanted, r.returncode, r.stdout, text)
            if faults:
                wrong.append("%s the calls for the player, %s: %s" % (name, case, faults))
    return wrong + ([] if several > 1 else ["only %d of the folders had several lines" % several])


def check_data(link, out, compiler):
    """port/link/data_folder.c's lines at the start, on folders made up here. The number of
    failures (0 or 1)."""
    def rel(p):
        return os.path.relpath(p, ROOT)
    source = ROOT / "port" / "link" / "data_folder.c"
    if not source.exists() or not hasattr(link, "data_words"):
        print("ok   data: skipped (this tree's link says nothing of the game's data)")
        return 0
    ddir = out / "data"
    data_remove(ddir)
    ddir.mkdir(parents=True)
    host, image = ddir / "data-host.c", ddir / "data.elf"
    host.write_text(DATA_HOST)
    base = link.folder_c_command("port/link") or (
        (["gcc", "-m32"] if compiler == "gcc" else ["clang", "--target=i686-linux-gnu"]) + link.PORT_C_FLAGS)
    q = link.run([f for f in base if f != "-c"] + ["-I.", "-Wl,--wrap=clock_gettime", "-o", rel(image),
                                                  rel(source), rel(host)])
    if q.returncode != 0:
        print("FAIL data: the program does not build: %s" % q.stderr[-500:])
        return 1
    env = test_settings.fresh()
    env["PORT_TEST_ROOT"] = str(ddir / "root")
    wrong = data_names_agree(source)

    def start(setting, wanted, **more):
        e = dict(env, **more)
        if setting is not None:
            e["HALO2_PORT_DRIVE_D"] = str(setting)
        r = subprocess.run([str(image)], capture_output=True, env=e, timeout=30, stdin=subprocess.DEVNULL)
        if "HALO2_PORT_DATA_CHECK" in more:
            # the look alone: main does not run, and the status says whether there was a line
            if r.stdout or r.returncode != bool(wanted):
                return "with HALO2_PORT_DATA_CHECK: exit %s, %r" % (r.returncode, r.stdout)
            r.returncode, r.stdout = 0, b"main ran\n"
        return data_line_faults(link, wanted, r.returncode, r.stdout, r.stderr)
    cases = data_cases(ddir)
    folders = dict((name, setting) for name, setting, wanted in cases)
    for name, setting, wanted in cases:
        faults = start(setting, wanted) or start(setting, wanted, HALO2_PORT_DATA_CHECK="1")
        if faults:
            wrong.append("%s: %s" % (name, faults))
    # a folder whose files come slowly: 30 s between two readings of the clock, then 6 (past the 20 s with the last)
    for seconds, wanted in (("30", ["only 1 of the 4 map files were looked at: they come slowly (30 s so far)"]),
                            ("6", [])):
        faults = start(folders["whole"], wanted, PORT_TEST_SLOW=seconds)
        if faults:
            wrong.append("%s s for each file: %s" % (seconds, faults))
    # the game's executable, by the loader's answer; beside a fault of the maps, and with no maps folder
    stops = "The menus work without it, and the game stops as a level or a match begins."
    cut = next(wanted for name, setting, wanted in cases if name == "cut")
    bare = next(wanted for name, setting, wanted in cases if name == "no maps")
    for why, folder, named, wanted in (
            ("1", "whole", None, ["default.xbe, is not beside the maps folder. " + stops]),
            ("1", "whole", "/no such/game.xbe", ["there is no file [/no such/game.xbe], which HALO2_PORT_XBE names"]),
            ("1", "whole", "", ["there is no file [], which HALO2_PORT_XBE names"]),
            ("2", "whole", None, ["the game's executable, default.xbe, cannot be opened. " + stops]),
            ("2", "whole", "/shut.xbe", ["the game's executable, /shut.xbe, cannot be opened. "]),
            ("3", "whole", None, ["the game's executable, default.xbe, is not one this program can read"]),
            ("3", "whole", "/other.xbe", ["the game's executable, /other.xbe, is not one this program can read"]),
            ("1", "cut", None, cut + ["is not beside the maps folder"]),
            ("1", "no maps", None, bare)):
        more = dict(PORT_TEST_VALUES=why, **({} if named is None else {"HALO2_PORT_XBE": named}))
        faults = start(folders[folder], wanted, **more) or \
            start(folders[folder], wanted, HALO2_PORT_DATA_CHECK="1", **more)
        if faults:
            wrong.append("the executable, answer %s, %s, named %s: %s" % (why, folder, named, faults))
    if (ddir / "nowhere").exists():
        wrong.append("the folder that is not there was made")
    taken = link.port_link_files()
    if "port/link/data_folder.c" not in taken:
        wrong.append("the link does not take the file")
    at_once = hasattr(link, "say_data_line")
    if at_once:
        wrong += data_lines_at_once(link, image, folders["cut"], env, ddir)
    wrong += data_player(link, base, cases, env, ddir)
    data_remove(ddir)
    if wrong:
        print("FAIL data: %d: %s" % (len(wrong), "; ".join(wrong)))
        return 1
    print("ok   data: %d folders, each with its lines and main run, and with HALO2_PORT_DATA_CHECK the lines and no "
          "main: nothing said of 4 whole ones; the folder not given, not there (and not made), a file, shut, the maps "
          "folder itself, a mark or a space at its name's end; no map, no menus, no level; maps of another build, cut "
          "short, with an empty end, of a length no map has, of another kind, 41 at once (8 named, the menus' map "
          "first); the fonts missing, empty, a file, one lacking or not whole; a name of over 1 KB whole; files that "
          "come slowly; the game's executable not there, not to be opened, not the right one, beside the maps folder or "
          "named by its setting; the build, the sizes and the versions as the game's source has them; the first line for a "
          "message window and the others for the log, where the runtime has the calls for that%s" % (
              len(cases), "; printed while the run goes, from the Linux run's pipe and a Windows run's file"
              if at_once else ""))
    return 0


def windows_path(path):
    """A host path as Wine's drive Z: names it."""
    return "Z:" + str(path).replace("/", "\\")


def check_data_windows(link, probe, out):
    """The same lines from a Windows program: data_folder.c and
    the runtime's host layer, linked with the older C library, under Wine
    with no display; and the start file demo.py writes for a Windows PC,
    with that program in the game's place. The number of failures (0 or
    1)."""
    rt, lacking = link.windows_owners(probe)
    tools = probe.windows_tools() if rt else None
    dll_dir = probe.windows_dll_dir(argparse.Namespace(windows_dlls=None)) if rt else None
    wine, why_not = probe.wine_ready() if tools and dll_dir else (None, "no Windows recipe, tools or DLLs")
    if not wine:
        print("ok   windata: skipped (%s)" % why_not)
        return 0
    ddir = out / "data-windows"
    data_remove(ddir)
    (ddir / "build").mkdir(parents=True)
    build, host, exe = ddir / "build", ddir / "build" / "data-host.c", ddir / "build" / "data.exe"
    host.write_text(DATA_HOST)

    def run(cmd):
        return link.run([str(c) for c in cmd])
    objects, wrong = [], []
    for cc, src in ((probe.WINDOWS_PORT_CC, "port/link/data_folder.c"),
                    (probe.WINDOWS_PORT_CC, os.path.relpath(host, ROOT)),
                    (rt.WINDOWS_CC, "port/runtime/host_windows.c")):
        objects.append(build / (Path(src).stem + ".obj"))
        q = run(list(cc) + ["-w", "-I.", "-c", src, "-o", objects[-1]])
        if q.returncode != 0:
            print("FAIL windata: %s does not compile for Windows: %s" % (src, q.stderr[-500:]))
            return 1
    starts, bad = probe.windows_start_objects(build, run)
    c_libraries = probe.windows_import_libraries(tools, dll_dir, build, run)
    if not starts or "msvcrt" not in c_libraries:
        print("FAIL windata: no start-up (%s) or no msvcrt.dll" % bad)
        return 1
    system = probe.windows_decorated_libraries(tools, dll_dir, build, run, objects + list(starts.values()))[0]
    q = run([tools["lld"]] + link.windows_link_flags(probe)[0] + ["/ENTRY:" + rt.WINDOWS_ENTRY, "/OUT:" + str(exe)] +
            objects + [starts["start"], starts["msvcrt"], c_libraries["msvcrt"][0]] + list(system))
    if q.returncode != 0 or not exe.exists():
        print("FAIL windata: the program does not link: %s" % (q.stdout + q.stderr)[-500:])
        return 1
    whole, _ = data_folder(ddir, "whole (1)")
    other, _ = data_folder(ddir, "other", build=b"02.01.07.4998")
    faulty, maps = data_folder(ddir, "faulty")
    (maps / "fonts" / "Two-13").unlink()
    data_map(maps / "a.map", extra=9000, empty=8000)
    disc, maps = data_folder(ddir, "disc", "disc")
    (maps / "MainMenu.map").unlink()
    (ddir / "bare").mkdir()
    deep = ddir / "long"
    while len(windows_path(deep)) < 960:
        deep = deep / ("n" * min(100, 975 - len(windows_path(deep))))
    deep.mkdir(parents=True)
    w = windows_path
    both = ["the font two-13, which font_table.txt names, is missing from", "a.map is not whole"]
    cases = [                    # name, the setting as a player types it, what each line must hold, the look alone
        ("whole", w(whole), [], False), ("whole, the look alone", w(whole), [], True),
        ("none", None, ["none. " + WINDOWS_FOLDER], False),
        ("not there", w(ddir / "nowhere"), ["there is no folder %s. %s" % (w(ddir / "nowhere"), WINDOWS_FOLDER)], False),
        ("marks", '"%s"' % w(whole), ["Take it off; %s is there." % w(whole)], False),
        ("a space", w(whole) + " ", ["Take it off; %s is there." % w(whole)], False),
        ("bare", w(ddir / "bare"), ["there is no maps folder in %s. " % w(ddir / "bare")], False),
        ("maps itself", w(disc / "disc"), ["is the maps folder itself. Start the game with play.cmd and the folder it is in ("], False),
        ("another build", w(other), ["4 of the 4 map files ("], False),
        ("faulty", w(faulty), both, False), ("faulty, the look alone", w(faulty), both, True),
        ("a long name", w(deep), ["there is no maps folder in %s. %s" % (w(deep), WINDOWS_FOLDER)], False)]
    # the start file, with this program in the game's place: name, its argument, the setting, its status, the words
    # its output has in this order, those it has not
    spec = importlib.util.spec_from_file_location("port_link_test_demo_w", ROOT / "port" / "window" / "demo.py")
    demo = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(demo)
    play = ddir / "play (x86)"
    play.mkdir()
    shutil.copyfile(exe, play / demo.WINDOWS_PROGRAM)
    (play / demo.WINDOWS_START).write_bytes(demo.windows_texts({})[0].encode("ascii"))
    wrong_with = "What is wrong with the folder of the game's files:"
    ended = "The game ended by itself."
    plays = [("faulty", faulty, None, 0, [wrong_with, "is missing from", "The game starts;", wrong_with, ended], []),
             ("whole", whole, None, 0, ["The game starts;", ended], [wrong_with]),
             ("a setting with marks", None, '"%s"' % w(whole), 0, ["The game starts;", ended], [wrong_with]),
             ("maps itself", disc / "disc", None, 2, ["is the maps folder itself: give the folder it is in."],
              ["The game starts", "There is no maps folder"])]
    batch = ["@echo off"]
    for i, (name, setting, wanted, look) in enumerate(cases):
        batch += ["setlocal", "set HALO2_PORT_DRIVE_D=" + setting if setting else "rem"]
        batch += ["set HALO2_PORT_DATA_CHECK=1"] if look else []
        at = w(ddir / ("case%d" % i))
        batch += ['"%s" > "%s.out" 2> "%s.err" < nul' % (w(exe), at, at), 'echo %%errorlevel%% > "%s.status"' % at,
                  "endlocal"]
    for i, (name, given, setting, status, has, has_not) in enumerate(plays):
        at = w(ddir / ("play%d" % i))
        batch += ["setlocal", "set HALO2_PORT_DRIVE_D=" + setting if setting else "rem",
                  'call "%s"%s > "%s.out" 2>&1 < nul' % (w(play / demo.WINDOWS_START),
                                                         ' "%s"' % w(given) if given else "", at),
                  'echo %%errorlevel%% > "%s.status"' % at, "endlocal"]
    (ddir / "cases.bat").write_bytes(("\r\n".join(batch) + "\r\n").encode("ascii"))
    env = dict((k, v) for k, v in test_settings.fresh(windows=True).items() if
               k not in ("DISPLAY", "WAYLAND_DISPLAY"))
    env.update(WINEDEBUG="-all", PORT_TEST_ROOT=w(ddir / "root"))
    # Wine is waited for, never stopped: every program here ends by itself
    subprocess.run([wine, "cmd", "/c", w(ddir / "cases.bat")], cwd=ROOT, env=env, stdin=subprocess.DEVNULL,
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)

    def result(which, end):
        file = ddir / (which + end)
        return file.read_bytes().replace(b"\r", b"") if file.exists() else b""
    for i, (name, setting, wanted, look) in enumerate(cases):
        status, stdout = result("case%d" % i, ".status").strip(), result("case%d" % i, ".out")
        if look:
            if stdout or status != (b"1" if wanted else b"0"):
                wrong.append("%s: status %r, %r" % (name, status, stdout))
            status, stdout = b"0", b"main ran\n"
        faults = data_line_faults(link, wanted, int(status or b"-1"), stdout, result("case%d" % i, ".err"))
        if faults:
            wrong.append("%s: %s" % (name, faults))
    for i, (name, given, setting, status, has, has_not) in enumerate(plays):
        said, place = result("play%d" % i, ".out").decode("utf-8", "replace"), 0
        for words in has:
            found = said.find(words, place)
            if found < 0:
                wrong.append("the start file, %s: not said in its place: %s" % (name, words))
                break
            place = found + len(words)
        if any(words in said for words in has_not) or result("play%d" % i, ".status").strip() != b"%d" % status:
            wrong.append("the start file, %s: status %r, %r" % (name, result("play%d" % i, ".status"), said[-600:]))
    data_remove(ddir)
    if wrong:
        print("FAIL windata: %d: %s" % (len(wrong), "; ".join(wrong)))
        return 1
    print("ok   windata: the Windows program under Wine: %d starts, each with its lines (marks and a space at the "
          "name's end as a command prompt leaves them, a name of 960 characters in a whole line, the look alone with "
          "its status); the start file of a Windows PC's folder %d times: what is wrong said before the game starts "
          "and after it, nothing said of a whole folder, a setting with marks taken, the maps folder itself refused" % (
              len(cases), len(plays)))
    return 0


def windows_names_args(jobs, sources=()):
    """port/link.py's options for a Windows image of the port's own files
    alone (check_windows_names), as windows_link reads them."""
    return argparse.Namespace(
        compiler="clang", target="msvc-elf", std=None, cc=None, host_headers=False, game_build=False,
        no_game_build=False, flag=[], port_flags=False, ms_native=False, game_opt=None, port_opt=None, define=[],
        jobs=jobs, reuse=True, windows_library=None, windows_source=list(sources), windows_dlls=None, windows_run=None,
        online_native=False, host_fp="sse", allow_left_out=False, allow_missing=False, stand_in=[], files=None)


def game_defines(text, name, demangled):
    """Whether the game's source (text) defines a name an image lacks: a
    function by its body, a variable by a line that names it; a variable
    only under a C++ name (a C name with no body in the source may be a C
    library's)."""
    word = re.escape(re.findall(r"[A-Za-z_]\w*", demangled.split("(")[0])[-1])
    if re.search(r"(?m)^[^\s/#*][^;{}()]*\b%s\s*\([^;{}]*\)\s*\{" % word, text):
        return True
    return name.startswith("?") and "(" not in demangled and \
        re.search(r"(?m)^[^\s/#*][^;(){}]*\b%s\b" % word, text) is not None


def check_windows_names(link, probe, out, jobs):
    """The Windows image linked with each C library DLL, the
    older one (msvcrt) among them, from the port's own files alone and by
    the link's own steps (windows_link): every name it lacks must be one
    the game's source defines. A name the C library lacks is so found in
    the round that brings it, without a build of the whole game. Then once more
    with a port file in which the compiler makes a call of cbrt, which the
    older library lacks too and no port file gives: it must be named, for
    msvcrt alone. That second link keeps every other object, and its log
    must still hold the command that built each one: port/online's tests
    compile their own file with it. The number of failures (0 or 1)."""
    rt, lacking = link.windows_owners(probe)
    if rt is None or not probe.windows_tools() or not probe.windows_dll_dir(windows_names_args(jobs)):
        print("ok   winnames: skipped (%s)" % (", ".join(lacking) or "no lld-link and its tools, or no folder of DLLs"))
        return 0
    wout = out / "winnames"
    wout.mkdir(parents=True, exist_ok=True)
    text = "\n".join(p.read_text(errors="replace") for p in sorted((ROOT / "src").glob("*.cpp")))
    wrong = []

    def lacked(sources):
        """{name: (demangled, who refers to it, the C libraries)}, or None and a line"""
        table = wout / "windows" / "undefined.tsv"
        if table.exists():
            table.unlink()
        lines = link.windows_link(windows_names_args(jobs, sources), probe, wout, [], {}, {}, [],
                                  lambda name: ("runtime", "?"))
        images = [wout / "windows" / ("image-%s.exe" % l) for l in probe.WINDOWS_C_LIBRARIES]
        if not table.exists() or not all(i.exists() for i in images):
            wrong.append("no image: %s" % " ".join(lines)[-600:])
            return {}
        rows = [r.split("\t") for r in table.read_text().splitlines()[1:]]
        return dict((r[2], (r[1], r[4], r[6])) for r in rows if not game_defines(text, r[2], r[1]))

    def not_logged(scratch):
        """The built port files the link's log has no compile command of
        (scratch: {port file: the file built in its place})"""
        ran = [l.split() for l in (wout / "windows" / "link.log").read_text(errors="replace").splitlines()
               if l.startswith("$ ")]
        logged = set(w[w.index("-c") + 1] for w in ran if "-c" in w[:-1])
        rows = [r.split("\t") for r in (wout / "windows" / "port-files.tsv").read_text().splitlines()[1:]]
        return sorted(r[0] for r in rows if r[1] == "built" and scratch.get(r[0], r[0]) not in logged)
    for name, (demangled, refs, libraries) in sorted(lacked([]).items()):
        wrong.append("%s, which %s refers to, is in no object, not the game's, and not in %s" % (
            demangled, refs, libraries))
    if not wrong:
        planted = wout / "pad-cbrt.c"
        planted.write_text((ROOT / "port" / "link" / "pad.c").read_text() +
                           "\ndouble port_link_test_cbrt(double x) { return __builtin_cbrt(x); }\n")
        got = lacked(["port/link/pad.c=%s" % planted])
        if [(d, r, l) for d, r, l in got.values()] != [("cbrt", "port/link/pad.c", "msvcrt")]:
            wrong.append("a compiler's call of cbrt in a port file is not told: %s" % got)
        silent = not_logged({"port/link/pad.c": str(planted)})
        kept = "# kept from an earlier build" in (wout / "windows" / "link.log").read_text(errors="replace")
        if silent or not kept:
            wrong.append("a relink's log has no command of %s" % ", ".join(silent[:5]) if silent else
                         "the second link kept no object")
        planted.unlink()
    if wrong:
        print("FAIL winnames: %s" % "; ".join(wrong)[:1500])
        return 1
    print("ok   winnames: the Windows images of the port's own files alone, for msvcrt.dll and for ucrtbase.dll, lack "
          "no name but the game's own; a compiler's call of cbrt put into one file is named, for msvcrt.dll alone; the "
          "log of a link that keeps the objects still has the command that built each")
    return 0


def check_work_list(link):
    """platform_work: undefined.tsv's rows of the platform's group, the most
    referenced first; a weak name is left out when only the port's own code
    names it, and stays when the game does. And optional_line: the summary
    names such a name, and has no line when there is none. The number of
    failures (0 or 1)."""
    def row(name, count, weak="", by=link.NAMED_BY_GAME, group="platform"):
        return (group, name, name, count, "", "", weak, by)
    rows = [row("two", 2), row("asked", 9, "weak", link.NAMED_BY_PORT), row("host", 9, group="runtime"), row("nine", 9),
            row("game", 1, "weak"), row("both", 1, "weak", link.NAMED_BY_BOTH), row("port", 3, "", link.NAMED_BY_PORT)]
    got = [r[1] for r in link.platform_work(rows)]
    if got != ["nine", "port", "two", "both", "game"]:
        print("FAIL worklist: %s" % got)
        return 1
    asked = ("platform", "port_made", "port_made", 1, "port/made/up.c", link.OPTIONAL_WHERE, "weak", link.NAMED_BY_PORT)
    said, none = link.optional_line(rows + [asked]), link.optional_line(rows)
    if none is not None or "port_made (called by port/made/up.c)" not in said or said.count("called by") != 1:
        print("FAIL worklist: a function of the port's that no file gives: %s, %s" % (said, none))
        return 1
    print("ok   worklist: the platform's names by how many objects reference them; a weak name of the port's own code alone "
          "is left out, and the summary names it")
    return 0


def check_symbols(link, out):
    """read_symbols' own reader: elf_symbols gives the names,
    types and sizes nm and readelf give (tool_symbols) for an object of
    each compiler with a symbol of every kind a link tells apart, at -O0
    and -O2, with a section a function; what it does not read (a COFF
    object, a cut-off file) it leaves to the tools. And a renamed copy --reuse keeps is made again when its object
    or its names change, and deleted with its object. The number of
    failures (0 or 1)."""
    d = out / "symbols"
    shutil.rmtree(d, ignore_errors=True)
    d.mkdir(parents=True)
    rel = lambda f: os.path.relpath(f, ROOT)
    (d / "kinds.cpp").write_text(SYMBOLS_SOURCE)
    fails, count, letters = [], 0, set()
    builds = [(cc, opts) for cc in (["gcc", "-m32"], ["clang", "--target=i686-linux-gnu"])
              for opts in (["-O0"], ["-O2", "-ffunction-sections", "-g"])]
    for i, (cc, opts) in enumerate(builds):
        obj = d / ("kinds%d.o" % i)
        p = link.run(cc + opts + ["-c", "-o", rel(obj), rel(d / "kinds.cpp")])
        if p.returncode != 0:
            fails.append("%s: the test object does not build: %s" % (cc[0], p.stderr[-200:]))
            continue
        own, tools = link.elf_symbols(obj.read_bytes()), link.tool_symbols(obj)
        if own != tools:
            fails.append("%s %s: %s" % (cc[0], opts[0], "left to the tools" if own is None else
                                        [(a, b) for a, b in zip(own, tools) if a != b][:3] or "another count"))
        count += len(tools)
        letters.update(t for n, t, size in tools)
    if not set("UwWVTtDdbB") <= letters:
        fails.append("the kinds in the test objects: %s" % "".join(sorted(letters)))
    left = [("a COFF object", ["clang", "--target=i686-pc-windows-msvc"], "kinds.cpp")]
    for what, cc, src in left:
        obj = d / "left.o"
        p = link.run(cc + ["-c", "-o", rel(obj), rel(d / src)])
        if p.returncode != 0 or link.elf_symbols(obj.read_bytes()) is not None or \
                link.read_symbols(obj) != link.tool_symbols(obj) or not link.read_symbols(obj):
            fails.append("%s: not left to the tools" % what)
    # many objects at once: each one's own symbols in their order, one written again since read again
    many = [d / "kinds0.o", d / "left.o", d / "kinds2.o"]
    want = [link.tool_symbols(o) for o in many]
    got = link.symbols_of(many, 2)
    got[0].clear()                                       # a caller's list is its own
    if link.symbols_of(many, 2) != want or link.symbols_of(many[::-1], 1) != want[::-1]:
        fails.append("symbols_of: not each object's own symbols in their order")
    shutil.copyfile(d / "kinds1.o", d / "again.o")
    before = link.symbols_of([d / "again.o"], 1)[0]
    shutil.copyfile(d / "kinds0.o", d / "again.o")
    if link.symbols_of([d / "again.o"], 1)[0] != want[0] or before == want[0]:
        fails.append("symbols_of: an object written again was not read again")
    whole = (d / "kinds0.o").read_bytes()
    if any(link.elf_symbols(whole[:n]) not in (None,) for n in (0, 20, 60, len(whole) // 2, len(whole) - 30)):
        fails.append("a cut-off object was read")
    # the renamed copies kept by --reuse
    objs = [d / "kinds0.o", d / "kinds2.o"]
    keys = [rel(o) for o in objs]
    tables = dict((k, link.read_symbols(o)) for k, o in zip(keys, objs))

    def renamed(objs, names):
        got = link.rename_objects(objs, keys[:len(objs)], tables, names, d / "renamed", 1, reuse=True)[0]
        return got, [f.stat().st_mtime_ns for f in got]
    names = {"port_test_function": "port_test_renamed"}
    first, second = renamed(objs, names), renamed(objs, names)
    if first != second or any(o == g for o, g in zip(objs, first[0])):
        fails.append("the renamed copies were made again with nothing changed")
    os.utime(objs[0], (time.time() + 5, time.time() + 5))
    third = renamed(objs, names)
    fourth = renamed(objs, {"port_test_function": "port_test_other"})
    if third[1][0] == first[1][0] or third[1][1] != first[1][1] or set(fourth[1]) & set(third[1]) or \
            "port_test_other" not in [n for n, t, size in link.read_symbols(fourth[0][1])]:
        fails.append("a renamed copy was kept though its object or its names changed, or made again though not")
    renamed(objs[:1], names)
    if [f.name for f in (d / "renamed").iterdir() if f.name.startswith("00001")]:
        fails.append("the copy of an object no longer linked was left")
    if fails:
        print("FAIL symbols: " + "; ".join(fails)[:900])
        return 1
    print("ok   symbols: %d symbols of %d test objects (types %s) read as nm and readelf read them; a COFF object left "
          "to the tools; many read at once, one written again read again; a renamed copy kept while its object and "
          "names are the same"
          % (count, len(builds), "".join(sorted(letters))))
    return 0


INDEX_TREE = {
    "src/one.cpp": '#include "../include/shared.h"\n#include "two.h"\n// @retail 0x00012345\n'
                   'int function_12345(int a)\n{\n    return a + g_1000;\n}\n'
                   '#if GAME_BUILD\nint g_1000 = 3;\n#else\nint g_1000;\n#endif\nstatic char *names[4];\n',
    "src/two.cpp": '#include "shared.h"\nshort g_2000[8];\n// @retail 0x20\nvoid s_shape::clear() { size = 0; }\n'
                   'static int unmarked(void) { return 1; }\n__declspec(noinline)\n/* @retail 0x40 */\n'
                   'int marked(void) { return 2; }\n',
    "src/two.h": "#define PORT_TEST_EMPTY\nextern short g_2000[];\ntypedef struct s_pair { int a, b; } pair_t;\n",
    "include/shared.h": '#include "deeper.h"\nstruct s_shape { int size; void clear(); };\nextern int g_1000;\n',
    "include/deeper.h": "typedef int (*handler_t)(int, char *);\ninline int twice(int a) { return a * 2; }\n",
    "port/platform/layer.h": "typedef unsigned long port_word;\nint port_call(port_word a);\n",
}
INDEX_FIELDS = ("defs", "decls", "var_decls", "declared_game", "declared_port", "retail", "typedefs", "cond_ranges",
                "empty_macros")


def check_sources(link, out):
    """What a relink reads of the source text: SourceIndex.scan
    from its record, kept_or_built and coff_symbols_of, on files made here.
    The number of failures (0 or 1)."""
    if not hasattr(link, "kept_or_built"):
        print("FAIL sources: port/link.py has no kept_or_built")
        return 1
    d = out / "sources"
    shutil.rmtree(d, ignore_errors=True)
    for name, text in INDEX_TREE.items():
        (d / name).parent.mkdir(parents=True, exist_ok=True)
        (d / name).write_text(text)
    fails, record, root = [], d / "record.json", link.ROOT

    def fields(index):
        # the names' order too: the lists are written in it
        return [repr(list(v.items()) if isinstance(v, dict) else sorted(v))
                for v in (getattr(index, f) for f in INDEX_FIELDS)]

    def compare(what, kept):
        """An index from the record against one from the text alone."""
        plain, again = link.SourceIndex().scan(), link.SourceIndex().scan(record, True)
        wrong = [f for f, a, b in zip(INDEX_FIELDS, fields(plain), fields(again)) if a != b]
        srcs = [n for n in INDEX_TREE if (d / n).exists()]
        if wrong or [sorted(plain.includes_of(s)) for s in srcs] != [sorted(again.includes_of(s)) for s in srcs]:
            fails.append("%s: the index differs in %s" % (what, ", ".join(wrong) or "the included files"))
        if again.kept_files != kept:
            fails.append("%s: %d files taken from the record, expected %d" % (what, again.kept_files, kept))
        return again
    link.ROOT = d
    try:
        first = link.SourceIndex().scan(record)
        if first.kept_files or not record.exists():
            fails.append("a first scan: %d files from a record, record written: %s" % (first.kept_files,
                                                                                   record.exists()))
        index = compare("nothing changed", len(INDEX_TREE))
        want = {"src/one.cpp": ["include/deeper.h", "include/shared.h", "src/two.h"],
                "src/two.cpp": ["include/deeper.h", "include/shared.h"], "include/deeper.h": []}
        got = dict((s, sorted(index.includes_of(s))) for s in want)
        if got != want:
            fails.append("the included files: %s" % got)
        # each mark is the next definition's alone
        marks = {"function_12345": "00012345", "s_shape::clear": "20", "marked": "40"}
        if index.retail != marks or index.branch_at("src/one.cpp", 9) != 1 or \
                "PORT_TEST_EMPTY" not in index.empty_macros or not index.defs.get("s_shape::clear") or \
                index.declared_port.get("port_call") != "port/platform/layer.h:2" or \
                "port_call" in index.declared_game or "g_1000" not in index.declared_game or \
                "handler_t" not in index.typedefs or "port_word" in index.typedefs:
            fails.append("the made-up tree's own facts are not in the index (addresses %s)" % dict(index.retail))
        if link.SourceIndex().scan(record, False).kept_files:
            fails.append("a link without --reuse took files from the record")
        # a file changed though its time says otherwise: the text decides
        st = (d / "src/two.cpp").stat()
        (d / "src/two.cpp").write_text(INDEX_TREE["src/two.cpp"].replace("g_2000", "g_3000"))
        os.utime(d / "src/two.cpp", ns=(st.st_atime_ns, st.st_mtime_ns))
        index = compare("a changed file", len(INDEX_TREE) - 1)
        if not index.defs.get("g_3000") or index.defs.get("g_2000"):
            fails.append("a changed file: its old names stayed")
        (d / "src/new.cpp").write_text("int g_4000;\n")
        (d / "src/one.cpp").unlink()
        index = compare("a new file and a deleted one", len(INDEX_TREE) - 1)
        if index.defs.get("function_12345") or not index.defs.get("g_4000"):
            fails.append("a deleted file's names stayed, or a new one's are missing")
        whole = record.read_text()
        for what, text in (("another link.py's record", whole.replace('"link.py": "', '"link.py": "0', 1)),
                           ("a cut-off record", whole[:len(whole) // 2]), ("a record of another shape", "[]")):
            record.write_text(text)
            compare(what, 0)
            if record.read_text() != whole:
                fails.append("%s was not written again" % what)
        # read in a process of its own, beside a first link's compilers
        record.write_text(whole.replace('"link.py": "', '"link.py": "0', 1))
        others = link.SourceIndex.record_counts(record)
        record.unlink()
        if others or link.SourceIndex.record_counts(record) or \
                not link.SourceIndex.beside_done(link.SourceIndex.scan_beside(record)) or \
                not link.SourceIndex.record_counts(record) or record.read_text() != whole:
            fails.append("the record of a process of its own is not the same, or counts when it must not")
        compare("read in a process of its own", len(INDEX_TREE))
    finally:
        link.ROOT = root
    # the order, and who does what: the questions here, one after another
    here, asked, made = threading.get_ident(), [], []

    def keep(n):
        asked.append((n, threading.get_ident()))
        return "kept %d" % n if n % 3 else None

    def build(n):
        made.append((n, threading.get_ident()))
        time.sleep(0.02 if n == 0 else 0)            # the first one done last
        return "built %d" % n
    got = list(link.kept_or_built(iter(range(10)), keep, build, 4))
    if got != ["kept %d" % n if n % 3 else "built %d" % n for n in range(10)] or \
            asked != [(n, here) for n in range(10)] or sorted(n for n, t in made) != [0, 3, 6, 9] or \
            any(t == here for n, t in made):
        fails.append("kept_or_built: %s; asked %s; built %s" % (got, asked, made))
    # the longest first; two pools that share one link's room; none begun once the link is stopped
    begun, now, most, guard = [], [0], [0], threading.Lock()

    def sized(n):
        with guard:
            begun.append(n)
            now[0] += 1
            most[0] = max(most[0], now[0])
        time.sleep(0.01)
        with guard:
            now[0] -= 1
        return n
    got = list(link.kept_or_built([3, 1, 4, 5, 9], lambda n: None, sized, 1, None, lambda n: n))
    if got != [3, 1, 4, 5, 9] or begun != [9, 5, 4, 3, 1] or most != [1]:
        fails.append("kept_or_built with sizes: %s, begun %s, %d at once" % (got, begun, most[0]))
    del begun[:]
    most[0], compiles = 0, link.Compiles(2)
    with concurrent.futures.ThreadPoolExecutor(1) as other:
        beside = other.submit(lambda: list(link.kept_or_built(range(100, 110), lambda n: None, sized, 2, compiles)))
        got = list(link.kept_or_built(range(10), lambda n: None, sized, 2, compiles)) + beside.result()
    if got != list(range(10)) + list(range(100, 110)) or most != [2]:
        fails.append("two pools with room for 2: %s, %d at once" % (got, most[0]))
    if sum(1 for n in begun[:12] if n >= 100) < 4:
        fails.append("the second pool waits for the end of the first: %s" % begun)
    del begun[:]
    try:
        with link.Compiles(1) as compiles:
            for n in link.kept_or_built(range(50), lambda n: None, sized, 1, compiles):
                raise KeyboardInterrupt
    except KeyboardInterrupt:
        pass
    if len(begun) > 3 or not compiles.stopped:
        fails.append("a stopped link went on to %d compiles" % len(begun))
    # a reader of the source in a process of its own that fails is not taken for done
    if link.SourceIndex.beside_done(os.fork() or os._exit(1)):
        fails.append("a reader that failed counts as done")
    # --short: a line cut where it is too long, and only there
    if [link.said("a" * n, 10) for n in (9, 10, 11)] != ["a" * 9, "a" * 10, "a" * 6 + " ..."] or \
            link.said("a" * 500, None) != "a" * 500:
        fails.append("said: %s" % [link.said("a" * n, 10) for n in (9, 10, 11)])
    # COFF objects' names, many at a time and one at a time
    nm, said = link.find_tool("llvm-nm"), "no llvm-nm: the COFF objects' names not checked"
    folder = d / "coff: objects"
    folder.mkdir()
    objs = [folder / ("o%d.obj" % i) for i in range(3)]
    for i, obj in enumerate(objs):
        (d / "coff.c").write_text("extern int port_test_far%d(int);\nint port_test_near%d = 1;\n"
                                  "int port_test_call%d(void) { return port_test_far%d(port_test_near%d); }\n"
                                  % ((i,) * 5))
        p = link.run(["clang", "--target=i686-pc-windows-msvc", "-c", "-o", str(obj), str(d / "coff.c")]) \
            if nm else None
        if p is None or p.returncode != 0:
            objs = []
            break
    if objs:
        many = link.coff_symbols_of(nm, objs)
        want = dict((o, (set(["_port_test_near%d" % i, "_port_test_call%d" % i]), set(["_port_test_far%d" % i])))
                    for i, o in enumerate(objs))
        near = dict((o, (set(n for n in a if "port_test" in n), b)) for o, (a, b) in many.items())
        if near != want or any(link.coff_symbols(nm, o) != many[o] for o in objs) or \
                sorted(link.coff_undefined(nm, objs)) != sorted((o, n) for o, (a, b) in many.items() for n in b):
            fails.append("COFF objects' names: %s" % many)
        said = "%d COFF objects' names read by one nm as by one each" % len(objs)
    shutil.rmtree(d)
    if fails:
        print("FAIL sources: " + "; ".join(fails)[:900])
        return 1
    print("ok   sources: the index from the record is the text's, name for name in the same order (%d files; one "
          "changed under its old time, one new, one deleted), each address mark is the next definition's, a record of "
          "another link.py's or cut off is read past and written again, and none is used without --reuse; "
          "kept_or_built asks on one thread, builds on others and keeps the order; %s" % (len(INDEX_TREE), said))
    return 0


LEFTOUT_TRIES = 6           # runs that end by themselves at the interrupt link.py gets
# a run that, unlike a run image, takes the interrupt itself and ends at
# once with status 7: its own end at the very moment link.py is interrupted
LEFTOUT_PROGRAM = ("import signal, sys, time\n"
                   "signal.signal(signal.SIGINT, lambda *a: sys.exit(7))\n"
                   "sys.stdout.write('ready\\n'); sys.stdout.flush()\n"
                   "time.sleep(30)\n")


SOURCE_FORM = r"""
/* generated by port/link/link_test.py: a scratch form of a port file. It
   reads a header of the port file's own folder and defines a name of its
   own, so the object shows which file was built. */
#include "host_paths.h"
int port_test_source_form(void) { return 324; }
"""


def check_source(link, out):
    """--source PORTFILE=FILE. scratch_sources on a made-up tree
    (what it takes and what it refuses), and build_port_sources on this
    tree with one port file built from a scratch form. The number of
    failures (0 or 1)."""
    import argparse as _argparse
    if not hasattr(link, "scratch_sources") or not hasattr(link, "port_link_files"):
        print("FAIL source: port/link.py has no scratch_sources or no port_link_files")
        return 1
    sdir = out / "source"
    if sdir.exists():
        shutil.rmtree(sdir)
    fails = []
    for rel in ("port/a/in.c", "port/a/in.cpp", "port/a/in_test.c", "port/a/b/deep.c", "port/top.c",
                "forms/form.c", "forms/form.cpp"):
        (sdir / rel).parent.mkdir(parents=True, exist_ok=True)
        (sdir / rel).write_text("\n")
    if link.port_link_files(sdir) != ["port/a/in.c", "port/a/in.cpp"]:
        fails.append("port_link_files: %s" % link.port_link_files(sdir))
    # two files whose objects would be one, and one name in two files
    said = link.one_object_twice(link.port_link_files(sdir))
    if "port/a/in.c and port/a/in.cpp" not in (said or "") or link.one_object_twice(["port/a/in.c", "port/b/in.c"]) or \
            link.one_object_twice(link.port_link_files()):
        fails.append("two files with one name: %r" % said)
    good, twice = [("a.c", [("one", "T", 4), ("two", "D", 4), ("weak", "W", 4)]), ("b.c", [("weak", "W", 4), ("one", "U", 0)])], \
        [("c.c", [("two", "T", 8)])]
    said = link.one_name_in_two(good + twice)
    if "two is defined in a.c and in c.c" not in (said or "") or "one is" in said or link.one_name_in_two(good):
        fails.append("one name in two files: %r" % said)
    got, wrong = link.scratch_sources(["port/a/in.c=forms/form.c", "./port/a/in.cpp=%s" % (sdir / "forms/form.cpp")],
                                      root=sdir, cwd=sdir)
    if wrong or got != {"port/a/in.c": "forms/form.c", "port/a/in.cpp": "forms/form.cpp"}:
        fails.append("two good pairs: %s, %s" % (got, wrong))
    refused = (("port/a/in_test.c=forms/form.c", "is a test"), ("port/a/b/deep.c=forms/form.c", "is no file of the port"),
               ("port/top.c=forms/form.c", "is no file of the port"), ("port/a/none.c=forms/form.c", "is no file of the port"),
               ("port/a/in.c=forms/none.c", "no file forms/none.c"), ("port/a/in.c", "wants PORTFILE=FILE"),
               ("port/a/in.c=", "wants PORTFILE=FILE"), ("port/a/in.c=forms/form.cpp", "is built by its ending"))
    for pair, why in refused:
        got, wrong = link.scratch_sources([pair], root=sdir, cwd=sdir)
        if got is not None or not wrong or why not in wrong or link.SOURCE_FLAG not in wrong:
            fails.append("%s: %s, %r (expected a refusal with %r)" % (pair, got, wrong, why))
    got, wrong = link.scratch_sources(["port/a/in.c=forms/form.c", "port/a/in.c=forms/form.c"], root=sdir, cwd=sdir)
    if got is not None or "given twice" not in (wrong or ""):
        fails.append("a pair given twice: %s, %r" % (got, wrong))
    outside = out.parent / "link-test-source-form.c"
    outside.write_text("\n")
    got, wrong = link.scratch_sources(["port/a/in.c=%s" % outside], root=sdir, cwd=sdir)
    if wrong or got != {"port/a/in.c": str(outside)}:
        fails.append("a form outside the tree keeps its whole path: %s, %r" % (got, wrong))
    outside.unlink()
    if link.source_built("port/a/in.c", {}) != ([], "port/a/in.c") or \
            link.source_built("port/a/in.c", {"port/a/in.c": "forms/form.c"}) != (
                ["-iquote", "port/a"], "forms/form.c"):
        fails.append("source_built: %s" % (link.source_built("port/a/in.c", {"port/a/in.c": "forms/form.c"}),))
    # this tree: one port file of the runtime's folder built from a form that lies elsewhere
    target = "port/runtime/paths.c"
    form, bad = sdir / "forms" / "paths_form.c", sdir / "forms" / "paths_bad.c"
    form.write_text(SOURCE_FORM)
    bad.write_text(SOURCE_FORM + "int port_test_source_bad(void) { return no_such_name_r324; }\n")
    seen = {}
    for name, other in (("good", form), ("bad", bad)):
        pairs, wrong = link.scratch_sources(["%s=%s" % (target, other)])
        if wrong:
            fails.append("this tree, %s: %s" % (name, wrong))
            continue
        ns = _argparse.Namespace(compiler="clang", scratch_sources=pairs, port_opt=None, define=[],
                                 online_native=False, target="msvc-elf", no_linux_names=False,
                                 no_member_tables=False, stand_in=[])
        only = link.port_link_files
        link.port_link_files = lambda root=None: [target]
        try:
            seen[name] = link.build_port_sources(ns, [], sdir / name)
        finally:
            link.port_link_files = only
    good = (seen.get("good") or [{}])[0]
    if good.get("status") != "built" or good.get("file") != target or \
            good.get("built_from") != os.path.relpath(form, ROOT) or \
            not good.get("object", "").endswith("port__runtime__paths.o"):
        fails.append("the form built in the port file's place: %s" % good)
    else:
        names = set(n for n, t, size in link.read_symbols(ROOT / good["object"]) if t in link.STRONG_TYPES)
        if names != {"port_test_source_form"}:
            fails.append("the object's names are %s (expected the form's one)" % sorted(names))
        if link.reach_commands([], [], [good])[0][0] != os.path.relpath(form, ROOT):
            fails.append("reach_commands names %s, not the form" % link.reach_commands([], [], [good])[0][0])
        if link.scratch_lines([good]) != ["  %s built from %s in its place (%s)" % (
                target, os.path.relpath(form, ROOT), link.SOURCE_FLAG)]:
            fails.append("scratch_lines: %s" % link.scratch_lines([good]))
    # a file whose folder's headers are named as the C library's
    # (the compiler layer's C file, which reads the host's): a copy of it
    # elsewhere builds, its folder in reach of quoted includes only
    layer = "port/compat/msvc_runtime.c"
    if (ROOT / layer).is_file():
        copy = sdir / "forms" / "layer_form.c"
        copy.write_text((ROOT / layer).read_text())
        pairs, wrong = link.scratch_sources(["%s=%s" % (layer, copy)])
        ns = _argparse.Namespace(compiler="clang", scratch_sources=pairs or {}, port_opt=None, define=[],
                                 online_native=False, target="msvc-elf", no_linux_names=False,
                                 no_member_tables=False, stand_in=[])
        only = link.port_link_files
        link.port_link_files = lambda root=None: [layer]
        try:
            got = (link.build_port_sources(ns, [], sdir / "layer") or [{}])[0]
        finally:
            link.port_link_files = only
        if wrong or got.get("status") != "built" or got.get("built_from") != os.path.relpath(copy, ROOT) or \
                "-iquote" not in got.get("command", []):
            fails.append("a copy of %s built in its place: %s, %s" % (layer, wrong, dict(
                (k, got.get(k)) for k in ("status", "error", "where"))))
    worse = (seen.get("bad") or [{}])[0]
    if worse.get("status") != "failed" or worse.get("built_from") != os.path.relpath(bad, ROOT) or \
            not worse.get("where", "").startswith(os.path.relpath(bad, ROOT) + ":") or \
            "no_such_name_r324" not in worse.get("error", ""):
        fails.append("a form that does not compile: %s" % worse)
    shutil.rmtree(sdir)
    if fails:
        print("FAIL source: " + "; ".join(fails))
        return 1
    print("ok   source: %s takes a port file of the Linux link and an existing file with the same ending (named "
          "from the tree's root when inside it), and refuses %d other pairs each with its reason; %s built from "
          "a form elsewhere has the form's one name under its own object name, with its folder's header found, "
          "and the result, the summary's line and the reach list name the form; a copy of the compiler layer's "
          "C file elsewhere builds too (its folder in reach of quoted includes only, so the host's headers are "
          "the ones it reads); a form that does not compile is a failed file with the form's place; two port files of "
          "one name in a folder, and one name defined in two port files, each stop the link with a sentence" % (
              link.SOURCE_FLAG, len(refused) + 1, target))
    return 0


def check_leftout(link, out):
    """The port files a link leaves out (port_files_by_rule on a
    made-up tree; the failing rows' words and port-left-out.tsv), and a
    Ctrl+C that comes as a run ends by itself (InterruptNotes; run_image
    with the caller's notes and with none). The number of failures (0 or
    1)."""
    if not hasattr(link, "port_files_by_rule") or not hasattr(link, "InterruptNotes"):
        print("FAIL leftout: port/link.py has no port_files_by_rule or no InterruptNotes")
        return 1
    ldir = out / "leftout"
    if ldir.exists():
        shutil.rmtree(ldir)
    fails = []
    # 1. by rule, on a made-up tree
    made = ["port/a/in.c", "port/a/in.cpp", "port/a/in_test.c", "port/a/in_test_host.cpp", "port/a/b/deep.c",
            "port/a/b/deep_test.c", "port/top.c", "port/a/not.h"]
    for rel in made:
        (ldir / rel).parent.mkdir(parents=True, exist_ok=True)
        (ldir / rel).write_text("\n")
    got = dict(link.port_files_by_rule(root=ldir))
    want = {"port/a/in_test.c": link.LEFT_OUT_TEST, "port/a/in_test_host.cpp": link.LEFT_OUT_TEST,
            "port/a/b/deep_test.c": link.LEFT_OUT_TEST, "port/a/b/deep.c": link.LEFT_OUT_FOLDER,
            "port/top.c": link.LEFT_OUT_FOLDER}
    if got != want:
        fails.append("port_files_by_rule: %s (expected %s)" % (sorted(got.items()), sorted(want.items())))
    if "port/a/b/deep.c" in dict(link.port_files_by_rule(["port/a/b/deep.c"], root=ldir)):
        fails.append("port_files_by_rule: a file the link takes anyway (used) is listed")
    # a file that does not compile: only GCC, and only in a header of the game's, lets the link go on
    for compiler, where, fails_link in (("clang", "include/a.h:1", "yes"), ("gcc", "include/a.h:1", "no"), ("gcc", "port/a/in.cpp:1", "yes")):
        row = link.left_out_unbuilt({"file": "port/a/in.cpp", "where": where, "error": "expected '('"}, compiler)
        if row[3] != fails_link:
            fails.append("left_out_unbuilt: %s at %s: %r" % (compiler, where, row))
    # 2. the rows' words and the list
    rows = [("windows", "port/a/in_test.c", link.LEFT_OUT_TEST, "no", "", "", ""),
            ("windows", "port/a/in.c", link.LEFT_OUT_COMPILE + " for Windows", "yes", "port/a/in.c:12",
             "use of undeclared identifier 'x'", "build/port/t/windows/port/port__a__in.log"),
            ("linux", "port/a/in_test.c", link.LEFT_OUT_TEST, "no", "", "", "")]
    if [r[1] for r in link.left_out_failing(rows)] != ["port/a/in.c"] or link.left_out_failing(rows, "linux"):
        fails.append("left_out_failing: %s, linux %s" % (link.left_out_failing(rows),
                                                         link.left_out_failing(rows, "linux")))
    named = link.left_out_named(link.left_out_failing(rows))
    if named != "port/a/in.c (port/a/in.c:12: use of undeclared identifier 'x')":
        fails.append("left_out_named: %r" % named)
    refused = link.left_out_line(rows, "windows", False)
    allowed = link.left_out_line(rows, "windows", True)
    quiet = link.left_out_line(rows, "linux", False)
    if named not in refused or "FAILS" not in refused or "1 " + link.LEFT_OUT_TEST not in refused:
        fails.append("left_out_line, refused: %r" % refused)
    if named not in allowed or "FAILS" in allowed or link.LEFT_OUT_FLAG not in allowed:
        fails.append("left_out_line, allowed: %r" % allowed)
    if "none that fails it" not in quiet or "1 " + link.LEFT_OUT_TEST not in quiet:
        fails.append("left_out_line, nothing failing: %r" % quiet)
    link.write_left_out(ldir / "port-left-out.tsv", rows)
    lines = (ldir / "port-left-out.tsv").read_text().splitlines()
    if lines[0].split("\t") != list(link.LEFT_OUT_COLUMNS) or len(lines) != 4 or \
            lines[1].split("\t")[:4] != ["windows", "port/a/in.c", link.LEFT_OUT_COMPILE + " for Windows", "yes"]:
        fails.append("port-left-out.tsv: %r" % lines[:2])
    # 3. InterruptNotes: Python's handler replaced and put back; an ignored interrupt left alone
    before = signal.signal(signal.SIGINT, signal.default_int_handler)
    try:
        notes = link.InterruptNotes()
        signal.pthread_kill(threading.main_thread().ident, signal.SIGINT)
        time.sleep(0.05)
        first, again = notes.take(), notes.take()
        notes.close()
        back = signal.getsignal(signal.SIGINT) is signal.default_int_handler
        if not notes.times or len(first) != 1 or again or not back:
            fails.append("InterruptNotes: noted %s, taken %s then %s, Python's handler back: %s" % (
                notes.times, first, again, back))
        signal.signal(signal.SIGINT, signal.SIG_IGN)
        ignored = link.InterruptNotes()
        kept = signal.getsignal(signal.SIGINT) is signal.SIG_IGN
        ignored.close()
        if ignored.noting or not kept or signal.getsignal(signal.SIGINT) is not signal.SIG_IGN:
            fails.append("InterruptNotes: an ignored interrupt is not left as it is")
        # 4. Ctrl+C as the run ends by itself: the run's own status, in every try
        program = ldir / "ends_at_interrupt.py"
        program.write_text(LEFTOUT_PROGRAM)
        seen = collections.Counter()
        for i in range(LEFTOUT_TRIES):
            own_notes = i % 2 == 0
            signal.signal(signal.SIGINT, signal.default_int_handler)
            notes = link.InterruptNotes() if own_notes else None
            timer = threading.Timer(0.8 + 0.05 * i, press_ctrl_c, [link])
            ended = {}
            timer.start()
            try:
                status, outs, err = link.run_image(sys.executable, ldir, 30, extra=[str(program)], ended=ended,
                                                   notes=notes)
                late = notes.take() if notes is not None else []
            except KeyboardInterrupt:
                status, late = "passed on", []
            finally:
                timer.cancel()
                if notes is not None:
                    notes.close()
            if status == 7 and not ended and own_notes and len(late) == 1:
                seen["the run's own end, status 7, the interrupt left in the caller's notes"] += 1
            elif status == "passed on" and not own_notes and not ended:
                seen["with no notes of the caller's: the interrupt passed on once the run's end was collected"] += 1
            elif status is None and ended.get("interrupted") is not None and ended.get("status") in (
                    7, -link.TIME_SIGNAL) and not ended.get("killed"):
                seen["the interrupt first, then the run's end (status %s)" % ended["status"]] += 1
            else:
                fails.append("try %d (%s): a run that ends with 7 at the interrupt reads status %s, ended %s, "
                             "notes %s" % (i + 1, "the caller's notes" if own_notes else "no notes", status,
                                           ended, late))
    finally:
        signal.signal(signal.SIGINT, before if before is not None else signal.SIG_DFL)
    shutil.rmtree(ldir)
    if fails:
        print("FAIL leftout: " + "; ".join(fails))
        return 1
    print("ok   leftout: a test and a file a folder deeper are left out by rule, a file in a folder of port/ is "
          "not; a file that does not compile is named with the place and text of the compiler's first error, "
          "fails its link unless %s and comes first in port-left-out.tsv; Ctrl+C is noted, not raised, and "
          "Python's handler put back; a run that ends by itself (status 7) at the interrupt, %d tries: %s" % (
              link.LEFT_OUT_FLAG, LEFTOUT_TRIES, "; ".join("%d %s" % (n, k) for k, n in sorted(seen.items()))))
    return 0


def check_windows_missing(link, out):
    """A name the port's own files refer to
    that a Windows image lacks gets a line of its own under the image's
    line (windows_port_missing, on made-up rows of windows/undefined.tsv)
    and fails the Windows step unless --allow-missing (windows_missing_line;
    link.py's MISSING_STATUS, apart from its other statuses). The number
    of failures (0 or 1)."""
    if not hasattr(link, "windows_port_missing"):
        print("FAIL winmissing: port/link.py has no windows_port_missing")
        return 1
    fails = []
    rows = [("platform", "port_thread_slot", "_port_thread_slot", 2,
             "port/runtime/threads.c, port/runtime/windows/start.c", "no object or import library defines it",
             "msvcrt"),
            ("game-not-emitted", "game_function", "_game_function", 1, "src/unknown_000100.cpp",
             "src/unknown_000100.cpp defines it in the Linux link; its COFF object does not", "msvcrt"),
            ("runtime", "_tls_index", "__tls_index", 3, "src/a.cpp, port/runtime/threads.c",
             "no object or import library of this link defines it", "msvcrt")]
    got = link.windows_port_missing("image-msvcrt.exe", rows)
    if [n for n, line in got] != ["port_thread_slot", "_tls_index"]:
        fails.append("windows_port_missing named %s (expected the two a port file refers to)" % [n for n, l in got])
    elif not got[0][1].startswith("    missing from image-msvcrt.exe: port_thread_slot (platform), referred to by "
                                  "port/runtime/threads.c, port/runtime/windows/start.c; ") or \
            "src/a.cpp" in got[1][1] or "referred to by port/runtime/threads.c;" not in got[1][1]:
        fails.append("windows_port_missing's lines: %r" % [line for n, line in got])
    refused = link.windows_missing_line(["_tls_index", "port_thread_slot"], False)
    allowed = link.windows_missing_line(["_tls_index"], True)
    if not refused.startswith("windows link: failed, names missing: 2 names") or \
            "exits with %d" % link.MISSING_STATUS not in refused or link.MISSING_FLAG not in refused:
        fails.append("windows_missing_line, refused: %r" % refused)
    if "failed" in allowed or link.MISSING_FLAG not in allowed or "1 name the port's" not in allowed:
        fails.append("windows_missing_line, allowed: %r" % allowed)
    if link.MISSING_STATUS in (0, link.LEFT_OUT_STATUS, link.INTERRUPT_STATUS, link.TIME_STATUS):
        fails.append("MISSING_STATUS %d is another status's" % link.MISSING_STATUS)
    if fails:
        print("FAIL winmissing: " + "; ".join(fails))
        return 1
    print("ok   winmissing: of 3 names an image lacks, the 2 a port file refers to each on a line of its own (the "
          "game file's own referrer left out of the line); the step's line says failed and link.py's status %d "
          "without %s, and only names them with it" % (link.MISSING_STATUS, link.MISSING_FLAG))
    return 0


SAMPLE_COMMAND_PROGRAM = r"""
# generated by port/link/link_test.py: a --sample-command program
import sys, time
with open(sys.argv[1], "a") as f:
    f.write(" ".join(sys.argv[2:]) + "\n")
print("called with %d arguments" % (len(sys.argv) - 1))
if sys.argv[2] == "fail":
    sys.exit(3)
if sys.argv[2] == "slow":
    time.sleep(30)
"""


def check_sample_command(link, out):
    """--sample-command's call after each
    Linux sample (Sampler.run_command, command_words): the program's own
    arguments, then the run's process id, the sample's seconds, its number
    and the game time ('-' when none read); its output and status in the
    log; a failing status counted; a program that outlasts
    SAMPLE_COMMAND_SECONDS stopped; one that does not start named. The
    number of failures (0 or 1)."""
    if not hasattr(link, "SAMPLE_COMMAND_SECONDS"):
        print("FAIL samplecmd: port/link.py has no --sample-command")
        return 1
    sdir = out / "samplecmd"
    if sdir.exists():
        shutil.rmtree(sdir)
    sdir.mkdir(parents=True)
    program, calls, log = sdir / "program.py", sdir / "calls.txt", sdir / "sample-command.log"
    program.write_text(SAMPLE_COMMAND_PROGRAM)
    fails = []

    def sampler(first):
        s = link.Sampler.__new__(link.Sampler)
        s.command, s.command_log, s.command_runs = [sys.executable, str(program), str(calls), first], log, []
        s.samples = []
        return s
    good = sampler("ok")
    for n, scripts in enumerate([(1234, []), None, (None, [])]):
        good.samples.append(None)
        good.run_command(4321, 2.5 * (n + 1), scripts)
    got = calls.read_text().splitlines() if calls.exists() else []
    if got != ["ok 4321 2.500 1 1234", "ok 4321 5.000 2 -", "ok 4321 7.500 3 -"]:
        fails.append("the arguments: %s" % got)
    if [r[1] for r in good.command_runs] != [0, 0, 0] or "called 3 times, each with status 0" not in \
            good.command_words():
        fails.append("three good calls: %s; %r" % (good.command_runs, good.command_words()))
    bad = sampler("fail")
    bad.samples.append(None)
    bad.run_command(4321, 1.0, None)
    if [r[1] for r in bad.command_runs] != [3] or "1 not with status 0 (the first at 1.0 s: 3)" not in \
            bad.command_words():
        fails.append("a failing call: %s; %r" % (bad.command_runs, bad.command_words()))
    kept = link.SAMPLE_COMMAND_SECONDS
    link.SAMPLE_COMMAND_SECONDS = 1
    try:
        slow = sampler("slow")
        slow.samples.append(None)
        t = time.monotonic()
        slow.run_command(4321, 1.0, None)
        took = time.monotonic() - t
    finally:
        link.SAMPLE_COMMAND_SECONDS = kept
    if [r[1] for r in slow.command_runs] != ["stopped"] or took > 10:
        fails.append("a call past the limit: %s after %.1f s" % (slow.command_runs, took))
    absent = sampler("ok")
    absent.command = [str(sdir / "no-such-program")]
    absent.samples.append(None)
    absent.run_command(4321, 1.0, None)
    text = log.read_text() if log.exists() else ""
    if [r[1] for r in absent.command_runs] != ["not started"] or "called with 6 arguments" not in text or \
            "== status 3," not in text or "not started:" not in text:
        fails.append("a program that is not there: %s; the log %r" % (absent.command_runs, text[-300:]))
    shutil.rmtree(sdir)
    if fails:
        print("FAIL samplecmd: " + "; ".join(fails))
        return 1
    print("ok   samplecmd: the program's own arguments, then the run's process id, the sample's seconds, its "
          "number and the game time ('-' when none); its output and status in the log; status 3 counted, a "
          "call past the limit stopped, a program that is not there named")
    return 0


SAMPLE_MODULE_FILE = r"""
# generated by port/link/link_test.py: a --sample-module file. Each call
# writes what its view holds as a line of JSON to the file its first word
# names; with the word 'raise' its sample then raises.
import json


def record(which, view):
    chain = []
    main = [r for r in view.threads if r[1]]
    if main and main[0][4] is not None:
        code = view.sampler.code
        at = code.function(main[0][4])
        chain = [at[1] if at else "?"] + [(code.function(a - 1) or (0, "?"))[1] for a, how in main[0][5][:3]]
    row = {"which": which, "number": view.number, "seconds": view.seconds, "pid": view.pid,
           "game_time": view.game_time, "texts": view.texts, "reads": sorted(view.reads),
           "labels": dict((k, v) for k, v in view.labels.items() if not isinstance(v, bytes)),
           "threads": len(view.threads), "chain": chain,
           "scripts": len(view.scripts[1]) if view.scripts else None, "picture": view.picture,
           "output": view.output, "errors": view.errors, "streams": [len(st.chunks) for st in view.streams],
           "words": view.words, "folder": str(view.folder), "link": hasattr(view.link, "Sampler")}
    with open(view.words[0], "a") as f:
        f.write(json.dumps(row) + "\n")
    view.say("%s %d" % (which, view.number))
    if "raise" in view.words and which == "sample":
        raise ValueError("made-up failure %d" % view.number)


def begin(view):
    record("begin", view)


def sample(view):
    record("sample", view)


def end(view):
    record("end", view)
"""

SAMPLE_LINES_COUNT = 40
SAMPLE_LINES_SOURCE = r"""
/* generated by port/link/link_test.py: a numbered line to each stream every
   50 ms, then the end (--sample-module's view of the run's streams) */
#define _POSIX_C_SOURCE 199309L
#include <stdio.h>
#include <time.h>
int main(void)
{
	struct timespec wait = { 0, 50000000 };
	int i;
	for (i = 0; i < %d; i++)
	{
		printf("out %%d\n", i);
		fflush(stdout);
		fprintf(stderr, "err %%d\n", i);
		nanosleep(&wait, 0);
	}
	return 0;
}
""" % SAMPLE_LINES_COUNT


class SampleTestStream(object):
    """A stream reader's lines so far, as Sampler.module_view reads them."""

    def __init__(self, chunks):
        self.chunks = list(chunks)


def check_sample_module(link, out, image, unlink):
    """--sample-module. The
    loader (load_sample_module) and what it refuses; the test program's
    'deep' run sampled with a file that writes down each view, and with
    Sampler.take and StreamLines.__init__ wrapped as a caller that loads
    link.py as a module wraps them; a host program's two streams given line
    by line; a sample function that raises. image: the test program (None:
    its run is left out). The number of failures (0 or 1)."""
    if not hasattr(link, "load_sample_module"):
        print("FAIL samplemod: port/link.py has no --sample-module")
        return 1
    import shlex
    mdir = out / "samplemod"
    if mdir.exists():
        shutil.rmtree(mdir)
    mdir.mkdir(parents=True)
    fails = []
    good, bare, broken = mdir / "module.py", mdir / "bare.py", mdir / "broken.py"
    good.write_text(SAMPLE_MODULE_FILE)
    bare.write_text("# generated by port/link/link_test.py: no sample function\ndef begin(view):\n    pass\n")
    broken.write_text("# generated by port/link/link_test.py: does not load\nimport port_test_no_such_module\n")
    other = mdir / "words.txt"
    other.write_text("generated by port/link/link_test.py: no Python at all\n")
    # the loader: the file, its path and the words after it
    mod, path, words = link.load_sample_module("%s first 'two words'" % shlex.quote(str(good)))
    if not callable(getattr(mod, "sample", None)) or Path(path) != good.resolve() or words != ["first", "two words"]:
        fails.append("the loader gave %s, %s" % (path, words))
    refused = []
    for text, word in (("", "no file named"), (str(mdir / "absent.py"), "no such file"),
                       (str(bare), "has no sample(view) function"),
                       (str(broken), "does not load: ModuleNotFoundError"),
                       (str(other), "does not load: SyntaxError"), ("'unclosed", "--sample-module:")):
        try:
            link.load_sample_module(text)
            refused.append("%r taken" % text)
        except SystemExit as e:
            if word not in str(e):
                refused.append("%r: %s" % (text, e))
    if refused:
        fails.append("the loader's refusals: %s" % "; ".join(refused))
    # the program itself: an option with no value, or without --sample,
    # stops it at once with its line, before it makes the tag's folder
    tag = "link-test-samplemod-refused"
    stopped = []
    for words, word in ((["--run", "5", "--sample", "1", "--sample-module", ""], "--sample-module: no file named"),
                        (["--run", "5", "--sample-module", str(good)], "--sample-module goes with --run and --sample"),
                        (["--run", "5", "--sample", "1", "--sample-command", ""],
                         "--sample-command: no program named")):
        q = subprocess.run([sys.executable, "-B", str(ROOT / "port" / "link.py"), "--tag", tag] + words,
                           capture_output=True, text=True, cwd=str(ROOT), timeout=120)
        if q.returncode != 1 or word not in q.stderr or (ROOT / "build" / "port" / tag).exists():
            stopped.append("%s: exit %s, %r" % (" ".join(words[-2:]), q.returncode, q.stderr.strip()[-160:]))
    if stopped:
        fails.append("port/link.py with a value it refuses: %s" % "; ".join(stopped))

    def rows_of(path):
        return [json.loads(l) for l in path.read_text().splitlines()] if path.exists() else []
    log = mdir / link.SAMPLE_MODULE_LOG
    seen = "left out (no test program)"
    if image is not None and not fails:
        # the 'deep' run: begin, a call a sample, end; and the wraps a caller
        # that loads link.py as a module makes see the same values
        calls = mdir / "calls.txt"
        specs = [w for w in WATCH_SPECS if w not in WATCH_BAD]
        sampler = link.Sampler(image, 0.2, unlink, {}, watch=specs, module=(mod, path, [str(calls), "two words"]),
                               module_log=log)
        take, init = link.Sampler.take, link.StreamLines.__init__
        wrapped, kept = [], []

        def init_and_keep(self, stream, t0, keep=None):
            init(self, stream, t0, keep)
            kept.append(self)

        def take_and_note(self, pid, seconds, may_stop):
            take(self, pid, seconds, may_stop)
            wrapped.append((seconds, dict((w[0], link.watch_text(v, w[3]))
                                          for w, v in zip(self.watches, self.watched[-1][1])),
                            self.samples[-1][2], [len(st.chunks) for st in kept]))
        link.StreamLines.__init__ = init_and_keep
        link.Sampler.take = take_and_note
        try:
            status, outs, err = link.run_image(image, out, 1.5, ["deep"], sampler=sampler, stamps=[])
        finally:
            link.Sampler.take, link.StreamLines.__init__ = take, init
        rows = rows_of(calls)
        n = len(sampler.samples)
        mids = rows[1:-1]
        bad = []
        if n < 3 or [r["which"] for r in rows] != ["begin"] + ["sample"] * n + ["end"]:
            bad.append("%d samples, calls %s" % (n, [r["which"] for r in rows]))
        else:
            first, last = rows[0], rows[-1]
            if first["number"] != 0 or first["texts"] or first["threads"] or first["game_time"] is not None or \
                    first["words"] != [str(calls), "two words"] or first["folder"] != str(mdir) or \
                    not first["link"] or first["pid"] <= 0 or first["seconds"] != 0:
                bad.append("begin's view %s" % first)
            if last["number"] != 0 or last["texts"] or last["seconds"] < mids[-1]["seconds"] or \
                    last["pid"] != first["pid"]:
                bad.append("end's view %s" % last)
            for k, (r, smp) in enumerate(zip(mids, sampler.samples)):
                texts = [r["texts"].get(w) for w in specs]
                if r["number"] != k + 1 or abs(r["seconds"] - smp[0]) > 1e-6 or r["game_time"] != 40 or \
                        r["scripts"] != 1 or r["reads"] != sorted(specs) or len(texts) != len(WATCH_WANT) or \
                        any(w is not None and g != w for g, w in zip(texts, WATCH_WANT)) or \
                        sorted(r["labels"]) != ["unit"] or r["labels"]["unit"] != 0x56780001 or \
                        r["threads"] < 1 or len(r["chain"]) < 3 or "port_test_deep_b" not in r["chain"][0] or \
                        "port_test_deep_a" not in r["chain"][1] or "port_test_calls" not in r["chain"][2]:
                    bad.append("sample %d's view %s" % (k + 1, r))
                    break
            # the wrapped take: called once a sample, after link.py's own, with the same values
            if len(wrapped) != n or len(kept) != 2 or any(
                    w[1] != r["texts"] or abs(w[0] - r["seconds"]) > 1e-6 or (w[2] or (None,))[0] != 40
                    for w, r in zip(wrapped, mids)):
                bad.append("the wrapped take saw %d samples and %d streams: %s" % (
                    len(wrapped), len(kept), wrapped[:1]))
            words = sampler.module_words()
            said = log.read_text() if log.exists() else ""
            if "called %d times and for its begin and end, no call raised" % n not in words or \
                    link.SAMPLE_MODULE_LOG not in words or "begin 0\nsample 1\n" not in said or \
                    not said.endswith("end 0\n"):
                bad.append("the words %r, the log %r" % (words, said[-120:]))
        if bad:
            fails.append("the 'deep' run (exit %s): %s" % (status, "; ".join(bad)[:900]))
        seen = "%d samples of the test program, each with its %d watched values, the label's, the game time, " \
            "the script thread and the main thread's chain, begin before and end after; a wrapped " \
            "Sampler.take and StreamLines.__init__ see the same" % (n, len(specs))
    # the run's streams, line by line: a host program that writes to both
    src, limage, lcalls = mdir / "lines.c", mdir / "lines.elf", mdir / "lines-calls.txt"
    src.write_text(SAMPLE_LINES_SOURCE)
    cc = [f for f in (link.folder_c_command("port/link") or
                      ["clang", "--target=i686-linux-gnu"] + link.PORT_C_FLAGS) if f != "-c"]
    q = link.run(cc + ["-o", os.path.relpath(limage, ROOT), os.path.relpath(src, ROOT)])
    if q.returncode != 0:
        fails.append("the lines program does not build: %s" % q.stderr[-300:])
    else:
        lsampler = link.Sampler(limage, 0.3, None, {}, module=(mod, path, [str(lcalls)]), module_log=log)
        status, outs, err = link.run_image(limage, mdir, 20, sampler=lsampler, stamps=[])
        rows = rows_of(lcalls)
        want_out = ["out %d" % i for i in range(SAMPLE_LINES_COUNT)]
        want_err = ["err %d" % i for i in range(SAMPLE_LINES_COUNT)]
        got_out = [l for r in rows for l in r["output"]]
        got_err = [l for r in rows for l in r["errors"]]
        early = sum(len(r["output"]) for r in rows if r["which"] == "sample")
        if status != 0 or got_out != want_out or got_err != want_err or early < 1 or not rows or \
                rows[-1]["which"] != "end" or rows[-1]["streams"] != [SAMPLE_LINES_COUNT] * 2 or \
                outs.split() != " ".join(want_out).split() or len(lsampler.samples) < 2:
            fails.append("the streams: exit %s, %d calls, %d samples, output %s..., errors %s..., %d lines given "
                         "at samples" % (status, len(rows), len(lsampler.samples), got_out[:3], got_err[:3], early))
        seen += "; a host program's %d lines of each stream given once each and in order, %d of the output's " \
            "at the %d samples and the rest at the end" % (SAMPLE_LINES_COUNT, early, len(lsampler.samples))
    # a sample function that raises: counted, the first few whole in the log
    rcalls, rlog = mdir / "raise-calls.txt", mdir / "raise.log"
    s = link.Sampler.__new__(link.Sampler)
    s.module, s.module_log, s.module_runs = (mod, path, [str(rcalls), "raise"]), rlog, []
    s.streams, s.streams_seen, s.module_raised = (SampleTestStream([b"a\n", b"b\n"]), SampleTestStream([b"e\n"])), \
        [0, 0], 0
    s.module_lock = threading.Lock()
    s.samples, s.watches, s.watched = [], [], []
    calls_made = link.SAMPLE_MODULE_KEPT + 2
    for k in range(calls_made):
        s.samples.append((float(k), [], None, None))
        if k == 3:
            s.streams[0].chunks.append(b"c\n")
        s.run_module("sample", 77, float(k))
    rows, text, words = rows_of(rcalls), rlog.read_text() if rlog.exists() else "", s.module_words()
    if s.module_raised != calls_made or text.count(" raised (") != link.SAMPLE_MODULE_KEPT or \
            "ValueError: made-up failure 1" not in text or "Traceback" not in text or \
            "%d raised (the first, sample at 0.0 s: ValueError: made-up failure 1)" % calls_made not in words or \
            [r["output"] for r in rows] != [["a", "b"], [], [], ["c"]] + [[]] * (calls_made - 4) or \
            [r["errors"] for r in rows] != [["e"]] + [[]] * (calls_made - 1):
        fails.append("a sample function that raises: %d raised, %d written, words %r, lines %s" % (
            s.module_raised, text.count(" raised ("), words, [r["output"] for r in rows]))
    # a file with no begin or end is not called for them
    only = link.Sampler.__new__(link.Sampler)
    only.module, only.module_log, only.module_runs = (bare, bare, []), None, []
    only.module_lock = threading.Lock()
    only.run_module("sample", 1, 0.0)
    if only.module_runs:
        fails.append("a file with no such function was called: %s" % only.module_runs)
    shutil.rmtree(mdir)
    if fails:
        print("FAIL samplemod: " + "; ".join(fails))
        return 1
    print("ok   samplemod: the file loaded with its words, and 6 values refused before a build (none, absent, no "
          "sample function, not loading, not Python, an open quote), port/link.py itself stopped by an empty value of either "
          "per-sample option and by one without --sample; %s; %d raising calls counted, %d written whole" % (
              seen, calls_made, link.SAMPLE_MODULE_KEPT))
    return 0


# the --sample-module file of check_watch_growth: a watch at the run's
# start, two after sample 2 (one the image lacks), and the --watch-file's
# new lines after samples 3 and 4, the second of them in two parts
WATCH_GROWTH_FILE = r"""# generated by port/link/link_test.py
def begin(view):
    view.say("begin %s" % view.watch("port_test_double:double"))


def grow(view, text):
    with open(view.words[0], "a") as f:
        f.write(text)


def sample(view):
    if view.number == 2:
        view.say("second %s" % view.watch("port_test_places+[port_test_none_index&0xffff]*12:float",
                                          "port_test_absent", "port_test_double:double"))
    elif view.number == 3:
        grow(view, "port_test_places_at->4+[unit&0xffff]*12:float2\nport_test_pl")
    elif view.number == 4:
        grow(view, "aces+[port_test_place_index&0xffff]*12:float3   # a comment\n"
                   "d=port_test_double:double\nport_test_places+[d]*4\n")
"""


def check_watch_growth(link, out, image, unlink):
    """The watches added while a
    run goes. WatchFile's looks at a file that grows; the test program's
    'deep' run with a module that adds watches and makes the --watch-file
    grow (WATCH_GROWTH_FILE); the Windows sampler over a stand-in for the
    run's process (WINSAMPLE_CHILD), its image moved when the file grows;
    and what port/link.py refuses. image: the test program (None: its run
    is left out). The number of failures (0 or 1)."""
    if not hasattr(link, "WatchFile"):
        print("FAIL watchadd: port/link.py has no --watch-file")
        return 1
    gdir = out / "watchadd"
    if gdir.exists():
        shutil.rmtree(gdir)
    gdir.mkdir(parents=True)
    fails, said = [], []
    # the file's reader: nothing new, nothing given; a last line with no
    # end once it stays the same; a line taken out gives the others again
    listed = gdir / "looks.txt"
    reader = link.WatchFile(str(listed))
    looks = [reader.look()]
    for text in ("# a comment\n\n a:2 # and one\nb", None, None, "b\nc\n", None, "c\n"):
        if text is not None:
            with open(listed, "a" if text == "b\nc\n" else "w") as f:
                f.write(text)
        looks.append(reader.look())
    whole = gdir / "whole.txt"
    whole.write_text("x\ny")
    looks.append(link.WatchFile(str(whole)).look(True))
    if looks != [[], ["a:2"], ["a:2", "b"], [], ["a:2", "bb", "c"], [], ["c"], ["x", "y"]]:
        fails.append("the file's looks gave %s" % looks)
    said.append("the file read when it has changed, a half-written last line kept back")
    if image is not None and not fails:
        module, listed = gdir / "module.py", gdir / "watches.txt"
        module.write_text(WATCH_GROWTH_FILE)
        listed.write_text("unit=port_test_place_index\n")
        log, added = gdir / link.SAMPLE_MODULE_LOG, gdir / link.WATCH_ADDED_FILE
        added.write_text("an earlier run's\n")
        first = "g_game_time_globals->8:4"
        sampler = link.Sampler(image, 0.2, unlink, {}, watch=[first], module=(
            link.load_sample_module(str(module))[0], module, [str(listed)]), module_log=log,
            watch_file=link.WatchFile(str(listed)), watch_log=added)
        status, outs, err = link.run_image(image, out, 3.0, ["deep"], sampler=sampler, stamps=[])
        none = "port_test_places+[port_test_none_index&0xffff]*12:float"
        want = [(first, "0x28"), ("port_test_double:double", "2.25"), ("unit=port_test_place_index", "0x56780001"),
                (none, ""), ("port_test_places_at->4+[unit&0xffff]*12:float2", "5 6.75"),
                ("port_test_places+[port_test_place_index&0xffff]*12:float3", "-4.25 5 6.75"),
                ("d=port_test_double:double", "2.25")]
        why = {"port_test_absent": "not in the image: port_test_absent",
               "port_test_places+[d]*4": "the index d is a double, not a whole number"}
        lens = [len(v) for t, v in sampler.watched]
        texts = [[link.watch_text(v, w[3]) for v, w in zip(vals, sampler.watches)] for t, vals in sampler.watched]
        note, lines = link.write_samples(gdir, sampler, lambda a: "0x%08x" % a, lambda fn: "port_test" in fn[1])
        table = [l.split("\t") for l in (gdir / "watch.tsv").read_text().splitlines()]
        at = ["%.1f" % t for t, v in sampler.watched]
        words = "added while the run went: 1 watch read from %s s, 1 watch read from %s s, 2 watches read from " \
            "%s s" % tuple(at[2:5]) if len(at) > 4 else "five samples"
        told = [l.split("\t") for l in added.read_text().splitlines()] if added.exists() else []
        bad = []
        if [w[0] for w in sampler.watches] != [w for w, t in want] or sampler.watch_why != why or \
                sorted(sampler.watch_bad) != sorted(why):
            bad.append("watched %s, not read %s" % ([w[0] for w in sampler.watches], sampler.watch_why))
        if lens != ([3, 3, 4, 5] + [7] * len(lens))[:len(lens)] or len(lens) < 6 or \
                any(t != [x for w, x in want][:len(t)] for t in texts):
            bad.append("%d samples, values %s, %s" % (len(lens), lens, texts[-1:]))
        if any(len(r) != 2 + len(want) for r in table) or len(table) != 5 or table[0][2:] != [w for w, t in want] or \
                table[1][5:] != [""] * 4 or table[-1][2:] != [t for w, t in want]:
            bad.append("watch.tsv %s" % table)
        if words not in note or "unit=port_test_place_index changed 0 times" not in note or \
                "port_test_absent (not in the image: port_test_absent)" not in note:
            bad.append("the words %s (expected %s)" % (note[-700:], words))
        if [r[1:] for r in told] != [["watch", "read"], [want[1][0], "from the next sample"],
                                     [want[2][0], "from the next sample"], [none, "from the next sample"],
                                     ["port_test_absent", "no: " + why["port_test_absent"]]] + \
                [[w, "from the next sample"] for w, t in want[4:7]] + \
                [["port_test_places+[d]*4", "no: " + why["port_test_places+[d]*4"]]] or \
                [r[0] for r in told[1:2]] != ["0.00"]:
            bad.append("%s %s" % (link.WATCH_ADDED_FILE, told))
        text = log.read_text() if log.exists() else ""
        if text != "begin {}\nsecond {'port_test_absent': 'not in the image: port_test_absent'}\n":
            bad.append("view.watch gave %r" % text)
        # what cannot be read is said once, however often it comes again
        again = sampler.add_watches(["port_test_absent", first])
        if again != {"port_test_absent": why["port_test_absent"]} or added.read_text().count("port_test_absent") != 2 \
                or len(sampler.watches) != len(want) or len(sampler.watch_bad) != 2:
            bad.append("given again: %s, %s" % (again, added.read_text()[-200:]))
        # a sample that finds the program ended leaves no row of nothing behind the last values
        gone = subprocess.Popen(["true"])
        gone.wait()
        rows, sampler.module = len(sampler.watched), None
        sampler.take(gone.pid, 99.0, False)
        if len(sampler.watched) != rows:
            bad.append("a sample of an ended program left the row %s" % (sampler.watched[-1],))
        if bad:
            fails.append("the 'deep' run (exit %s): %s" % (status, "; ".join(bad)[:1800]))
        said.append("the test program's run: 1 watch at its start and 7 more by the file and by view.watch, each read "
                    "from its own sample on (%s watches in %d samples), 2 that cannot be read named at once" % (
                        ", ".join(str(n) for n in lens[:5]), len(lens)))
    # the Windows run's sampler: the file grows once the image's place in
    # the run's process is known
    if hasattr(link, "WindowsSampler") and not fails:
        image_file, map_file, listed = gdir / "image-run.exe", gdir / "image-run.map", gdir / "windows.txt"
        image_file.write_bytes(b"MZ" + bytes(0x2000 - 2))
        map_file.write_text(winsample_map(link.WINDOWS_BASE))
        listed.write_text("")
        wlog = gdir / ("windows-" + link.WATCH_ADDED_FILE)
        sampler = link.WindowsSampler(map_file, 0.2, None, ["g_4e0001"], watch_file=link.WatchFile(str(listed)),
                                      watch_log=wlog)
        setting = "Z:" + str(gdir / "run" / "root")
        reader = link.WindowsProgressReader(image_file, "HALO2_PORT_ROOT=" + setting, [], time.monotonic(), sampler)
        reader.start()
        child = subprocess.Popen([sys.executable, "-I", "-c", WINSAMPLE_CHILD % dict(
            WINSAMPLE_PLACES, offset=link.GAME_TIME_OFFSET), str(image_file)],
            env=dict(os.environ, HALO2_PORT_ROOT=setting))
        while not sampler.watched and child.poll() is None:
            time.sleep(0.02)
        listed.write_text("deep=port_test_pointer->8\ng_4e0999\nport_test_pointer->4+[deep&0x6]:2\n")
        child.wait()
        reader.join(5)
        reader.stop()
        # a sample that comes as the program ends leaves no row of nothing behind the last values
        sampler.take(lambda place, size: None, 99.0)
        values = [v for s, v in sampler.watched]
        note, lines = link.write_samples(gdir, sampler, lambda a: "0x%x" % a, lambda f: True)
        if not values or len(values[0]) != 1 or values[-1] != [3, 0xabcd, 0xabcd] or not sampler.delta or \
                sampler.watch_bad != ["g_4e0999"] or "added while the run went: 2 watches read from" not in note or \
                "g_4e0999\tno: not in the image" not in wlog.read_text():
            fails.append("the Windows run's sampler: %s, moved by %#x, not read %s; %s" % (
                values[:1] + values[-1:], sampler.delta, sampler.watch_bad, note[-300:]))
        said.append("the Windows run's sampler, its image moved by %#x, 2 more read from the next sample on" %
                    sampler.delta)
    # port/link.py itself: refused before it makes the tag's folder
    tag, short, wrong = "link-test-watchadd-refused", gdir / "short.txt", gdir / "wrong.txt"
    short.write_text("unit=g_player_records->0x44->0x2c\n")
    wrong.write_text("unit=g_player_records->0x44->0x2c\ng_object_headers->0x44->8+[unit\n")
    for words, word in ((["--watch-file", str(short)], "--watch-file goes with --sample"),
                        (["--sample", "1", "--watch-file", str(gdir / "absent.txt")], "--watch-file: no such file"),
                        (["--sample", "1", "--watch-file", ""], "--watch-file: no such file: none named"),
                        (["--sample", "1", "--watch-file", str(wrong)], "']' is missing"),
                        (["--sample", "1", "--watch", "unit=g_player_records", "--watch-file", str(short)],
                         "the label unit is given twice")):
        q = subprocess.run([sys.executable, "-B", str(ROOT / "port" / "link.py"), "--tag", tag, "--run", "5"] + words,
                           capture_output=True, text=True, cwd=str(ROOT), timeout=120)
        if q.returncode != 1 or word not in q.stderr or (ROOT / "build" / "port" / tag).exists():
            fails.append("port/link.py %s: exit %s, %r" % (" ".join(words[-2:]), q.returncode, q.stderr.strip()[-200:]))
    shutil.rmtree(gdir)
    if fails:
        print("FAIL watchadd: " + "; ".join(fails))
        return 1
    print("ok   watchadd: %s; port/link.py stopped by --watch-file without --sample, by no file and by one that is "
          "not there, by a line that cannot be read and by a label --watch has" % "; ".join(said))
    return 0


def check_bridge(link, compile_cmd, out, drv, asm, compiler):
    """A Linux-named link's bridge (port/link.py's linux_names): the game
    file's calls reach the port's Microsoft-named definitions through the
    generated jumps, with the calls' own results and stack pointer, and a
    name whose declaration disagrees with the definition is not bridged.
    The number of failures (0 or 1)."""
    import argparse as _argparse
    def rel(p):
        return os.path.relpath(p, ROOT)
    cpp = bool(link.find_tool("llvm-undname"))
    bdir = out / "bridge"
    bdir.mkdir(parents=True, exist_ok=True)
    game, port = bdir / "bridge-game.cpp", bdir / "bridge-port.c"
    game.write_text(BRIDGE_GAME)
    port.write_text(BRIDGE_PORT)
    gobj, pobj = bdir / "bridge-game.o", bdir / "bridge-port.o"
    q = link.run(list(compile_cmd) + ["-DPORT_TEST_BRIDGE_CPP=%d" % cpp, "-c", "-o", rel(gobj), rel(game)])
    if q.returncode != 0:
        print("FAIL bridge: the game file does not compile: %s" % q.stderr[-500:])
        return 1
    # built as the runtime's own files are (its folder's command: clang,
    # whose assembler reads a Microsoft name as a label; GCC's does not)
    pcmd = link.folder_c_command("port/runtime") or (asm + ["-std=c99", "-O1"])
    q = link.run(pcmd + ["-c", "-o", rel(pobj), rel(port)])
    if q.returncode != 0:
        print("FAIL bridge: the port file does not compile: %s" % q.stderr[-500:])
        return 1
    second, sobj = bdir / "bridge-second.c", bdir / "bridge-second.o"
    second.write_text(BRIDGE_SECOND)
    q = link.run(pcmd + ["-c", "-o", rel(sobj), rel(second)])
    if q.returncode != 0:
        print("FAIL bridge: the second port file does not compile: %s" % q.stderr[-500:])
        return 1
    built = [{"file": rel(game), "status": "built", "object": rel(gobj)}]
    port_built = [{"file": rel(port), "status": "built", "object": rel(pobj)},
                  {"file": rel(second), "status": "built", "object": rel(sobj)}]
    tables = dict((r["object"], link.read_symbols(ROOT / r["object"])) for r in built + port_built)
    host = _argparse.Namespace(runtime={}, helper={})
    ns = _argparse.Namespace(compiler=compiler)
    # the check units of the game file need the flag the object had
    cmd = list(compile_cmd) + ["-DPORT_TEST_BRIDGE_CPP=%d" % cpp]
    rows, res, note, renames, aside = link.linux_names(ns, cmd, bdir, built, port_built, tables, host, 1)
    status = dict((r[0], r[8]) for r in rows)
    want = {"port_test_bridge_s": "bridged", "port_test_bridge_f": "bridged"}
    if cpp:
        want["_Z20port_test_bridge_cppmPKc"] = "bridged"
        # the other way round: the Microsoft name the port file calls, to the game's operator delete
        want["??3@YAXPAX@Z"] = "bridged"
        # and the one a second port file defines itself: bridged the same way, its definition aside
        want["??_V@YAXPAX@Z"] = "bridged"
        # and the game's global the port file fills by its Microsoft name: given the game's name
        want["?port_test_bridge_level@@3JA"] = "bridged"
    wide = status.get("?port_test_bridge_wide@@3MA", "")
    if cpp and (renames != {"?port_test_bridge_level@@3JA": "port_test_bridge_level"} or
                not wide.startswith("not bridged: the port names it as a number of 4 bytes; the game's is 8")):
        print("FAIL bridge: the game's globals the port file names: renames %s (expected the long one's only), "
              "and the one named as a float where the game's is a double: %r" % (renames, wide))
        return 1
    if not cpp and renames:
        print("FAIL bridge: with no demangler no global may be renamed, but %s" % renames)
        return 1
    back = dict((r[0], r[2]) for r in rows).get("??3@YAXPAX@Z")
    if cpp and back != link.GAME_RUNTIME_PREFIX + "_ZdlPv":
        print("FAIL bridge: operator delete's Microsoft name is bridged to %s (expected the game's, %s)" % (
            back, link.GAME_RUNTIME_PREFIX + "_ZdlPv"))
        return 1
    back = dict((r[0], r[2]) for r in rows).get("??_V@YAXPAX@Z")
    if cpp and (back != link.GAME_RUNTIME_PREFIX + "_ZdaPv" or aside != {rel(sobj): {"??_V@YAXPAX@Z"}}):
        print("FAIL bridge: the array form's Microsoft name, which a port file defines, is bridged to %s "
              "(expected the game's, %s), and what steps aside is %s (expected that file's definition)" % (
                  back, link.GAME_RUNTIME_PREFIX + "_ZdaPv", aside))
        return 1
    if not cpp and aside:
        print("FAIL bridge: with no demangler nothing may step aside, but %s does" % aside)
        return 1
    if any(status.get(k) != v for k, v in want.items()) or \
            not status.get("port_test_bridge_bad", "").startswith("not bridged: the game calls it as __stdcall, 4 bytes"):
        print("FAIL bridge: the rows say %s" % status)
        return 1
    objects = [gobj, pobj, sobj, ROOT / res["object"]]
    keys = [rel(o) for o in objects]
    tables[keys[3]] = link.read_symbols(objects[3])
    names, _ = link.link_name_map(tables)
    names.update(renames)
    if names or aside:
        objects, _ = link.rename_objects(objects, keys, tables, names, bdir / "objects", 1, aside=aside)
    if cpp:
        # in the link's copy the second file's definition is local, and the bridge's is the global one
        kinds = dict((n, t) for n, t, size in link.read_symbols(objects[2]) if n.startswith("??_V"))
        if sorted(kinds.values()) != ["t"]:
            print("FAIL bridge: the definition that steps aside is not local in the link's copy: %s" % kinds)
            return 1
    image = bdir / "bridge.elf"
    q = link.run(drv + ["-no-pie", "-o", rel(image)] + [rel(o) for o in objects] +
                 ["-Wl,--unresolved-symbols=ignore-all"])
    if q.returncode != 0 or not image.exists():
        print("FAIL bridge: the link failed: %s" % q.stderr[-500:])
        return 1
    r = subprocess.run([str(image)], capture_output=True, timeout=30, stdin=subprocess.DEVNULL)
    got = r.stdout.decode("latin-1").strip()
    expect = "port test: bridge 0057 0234 %s same" % ("0963" if cpp else "0000")
    if r.returncode != 0 or got != expect:
        print("FAIL bridge: exit %d, %r (expected %r)" % (r.returncode, got, expect))
        return 1
    print("ok   bridge: %d names bridged (a standard call, a fast call%s), each call's result and the stack "
          "pointer as the call's own; the one declared with 4 bytes against the port's @8 not bridged" % (
              len(want), ", a C++ standard call; and the other way round operator delete's Microsoft name, "
              "which only the port file calls, to the game's operator delete, and the array form's, which a "
              "second port file defines itself: that definition steps aside (local in the link's copy, still "
              "that file's own call's), and the first file's call reaches the game's; and a global of the "
              "game's the port file fills by its Microsoft name, given the game's name, while one it names as "
              "a float where the game's is a double is left alone" if cpp
              else "; no llvm-undname, so no C++ name"))
    return 0


def check_members(link, compile_cmd, out, drv, asm, compiler):
    """A Linux-named link's objects and members of a class: the port's
    replacement of an object whose table the game builds by hand
    (port_replacements), and the members, datum and table the port's C code
    defines under Microsoft names (linux_names), linked as port/link.py
    links them and run; then the same link without the replacement, whose
    hand-built object must fail. The number of failures (0 or 1)."""
    import argparse as _argparse
    if not link.find_tool("llvm-undname"):
        print("ok   members: skipped (no llvm-undname, so no C++ Microsoft name is read)")
        return 0
    def rel(p):
        return os.path.relpath(p, ROOT)
    mdir = out / "members"
    if mdir.exists():
        shutil.rmtree(mdir)
    mdir.mkdir(parents=True)
    game, port, repl = mdir / "members-game.cpp", mdir / "members-port.c", mdir / "members-replace.cpp"
    game.write_text(MEMBERS_GAME)
    port.write_text(MEMBERS_PORT)
    repl.write_text(MEMBERS_REPLACEMENT)
    pcmd = (link.folder_c_command("port/runtime") or (asm + ["-std=c99", "-O1"])) + [link.HOST_MEMBER_CALL_DEFINE]
    for src, cmd in ((game, list(compile_cmd)), (port, pcmd), (repl, list(compile_cmd))):
        q = link.run(cmd + ["-c", "-o", rel(src.with_suffix(".o")), rel(src)])
        if q.returncode != 0:
            print("FAIL members: %s does not compile: %s" % (src.name, q.stderr[-500:]))
            return 1
    gobj, pobj, robj = game.with_suffix(".o"), port.with_suffix(".o"), repl.with_suffix(".o")
    host = _argparse.Namespace(runtime={}, helper={})
    ns = _argparse.Namespace(compiler=compiler, target="i686-linux-gnu", no_linux_names=False)
    expect = "port test: members 0006 002a 0007 0013 001b 0003 same"
    for replace in (True, False):
        built = [{"file": rel(game), "status": "built", "object": rel(gobj)}]
        port_built = [{"file": rel(port), "status": "built", "object": rel(pobj)}]
        if replace:
            port_built.append({"file": rel(repl), "status": "built", "object": rel(robj)})
        tables = dict((r["object"], link.read_symbols(ROOT / r["object"])) for r in built + port_built)
        ldir = mdir / ("replaced" if replace else "control")
        ldir.mkdir()
        rows, res, note, renames, _ = link.linux_names(ns, list(compile_cmd), ldir, built, port_built, tables,
                                                       host, 1)
        status = dict((r[0], r[8]) for r in rows)
        want = {"_ZN17port_test_libraryC2El": "bridged", "_ZN16port_test_device5scaleEl": "bridged",
                "_ZN16port_test_device5countE": "bridged", "_ZTV14port_test_view": "bridged"}
        if any(status.get(k) != v for k, v in want.items()) or \
                not status.get("_ZTV17port_test_counted", "").startswith("not bridged: the class has a virtual") or \
                renames != {"?count@port_test_device@@2JA": "_ZN16port_test_device5countE"}:
            print("FAIL members: the rows say %s; renames %s" % (status, renames))
            return 1
        port_built.append(res)
        tables[res["object"]] = link.read_symbols(ROOT / res["object"])
        rrows, weaken = link.port_replacements(tables, built, port_built)
        want_rows = [["port_test_hand_object", rel(repl), "4", rel(game), "4", "replaced"]] if replace else []
        if rrows != want_rows or dict(weaken) != ({rel(gobj): {"port_test_hand_object"}} if replace else {}):
            print("FAIL members: the replacements say %s, %s" % (rrows, dict(weaken)))
            return 1
        objects = [gobj, pobj] + ([robj] if replace else []) + [ROOT / res["object"]]
        keys = [r["object"] for r in built + port_built]
        names, _ = link.link_name_map(tables)
        names.update(renames)
        objects, _ = link.rename_objects(objects, keys, tables, names, ldir / "objects", 1, weaken)
        image = ldir / "members.elf"
        q = link.run(drv + ["-no-pie", "-o", rel(image)] + [rel(o) for o in objects] +
                     ["-Wl,--unresolved-symbols=ignore-all", "-Wl,--allow-multiple-definition"])
        if q.returncode != 0 or not image.exists():
            print("FAIL members: the link failed: %s" % q.stderr[-500:])
            return 1
        r = subprocess.run([str(image)], capture_output=True, timeout=30, stdin=subprocess.DEVNULL)
        got = r.stdout.decode("latin-1").strip()
        if replace and (r.returncode != 0 or got != expect):
            print("FAIL members: exit %d, %r (expected %r)" % (r.returncode, got, expect))
            return 1
        if not replace and r.returncode == 0 and got == expect:
            print("FAIL members: the control (no replacement) gave the replaced object's results")
            return 1
        if not replace:
            control = "exit %d, %r" % (r.returncode, got)
    print("ok   members: the hand-built object's calls go through the port's replacement, and a constructor, "
          "a member, a static datum and a table of 3 slots the port's C code defines under Microsoft names "
          "are bridged, each result and the stack pointer as the calls' own; the table of a class with a virtual "
          "destructor is left alone; without the replacement: %s" % control)
    return 0


# the replaced function: a game file's own, by its decorated name, with a call from the same file; and a port file that
# defines that name and marks it
REPLACED_GAME = """extern "C" int printf(const char *, ...);
long __stdcall port_test_decorated(long value, long *more) { *more = 7; return value + 1; }
int main(int count, char **words)
{
	long more = 0, got;
	(void)words;
	got = port_test_decorated(count, &more);
	printf("port test: replaced %ld %ld\\n", got, more);
	return 0;
}
"""
REPLACED_PORT = """#define NAME "?port_test_decorated@@YGJJPAJ@Z"
long __attribute__((stdcall)) port_test_ours(long value, long *more) __asm__(NAME);
long __attribute__((stdcall)) port_test_ours(long value, long *more) { *more = 40; return value + 100; }
extern const char port_test_mark __asm__("port_link_replaces_" NAME);
const char port_test_mark = 1;
"""


def check_replaced(link, compile_cmd, out, drv, asm):
    """A port file that takes the place of a game's function with a decorated name (port_replacements, rename_objects,
    replaced_in_image): the game's definition is weak in the link's copy, whichever tool makes it, the program calls the
    port's in either order of the objects, and the count that goes into the log says so. Without the mark the program
    has the game's, and the count sees that too. The number of failures (0 or 1)."""
    rdir = out / "replaced"
    shutil.rmtree(rdir, ignore_errors=True)
    rdir.mkdir(parents=True)

    def rel(p):
        return os.path.relpath(p, ROOT)
    game, port = rdir / "game.cpp", rdir / "port.c"
    game.write_text(REPLACED_GAME)
    port.write_text(REPLACED_PORT)
    for src, cmd in ((game, list(compile_cmd)), (port, asm + ["-std=c99", "-O1"])):
        q = link.run(cmd + ["-c", "-o", rel(src.with_suffix(".o")), rel(src)])
        if q.returncode:
            print("FAIL replaced: %s does not compile: %s" % (src.name, q.stderr[-500:]))
            return 1
    name = "?port_test_decorated@@YGJJPAJ@Z"
    keys = [rel(game.with_suffix(".o")), rel(port.with_suffix(".o"))]
    built, port_built = ([{"file": rel(f), "status": "built", "object": k}] for f, k in zip((game, port), keys))
    tables = dict((k, link.read_symbols(ROOT / k)) for k in keys)
    rows, weaken = link.port_replacements(tables, built, port_built)
    if dict(weaken) != {keys[0]: {name}} or [r[5].split(" (")[0] for r in rows] != ["replaced"]:
        print("FAIL replaced: the marks read as %s, %s" % (rows, dict(weaken)))
        return 1
    names, unlink = link.link_name_map(tables)
    tools = [t for t in ("objcopy", "llvm-objcopy") if shutil.which(t)] + [
        t for t in ("llvm-objcopy-%d" % v for v in range(30, 10, -1)) if shutil.which(t)][:1]
    find = link.find_tool
    for tool in tools:
        for marked in (True, False):
            for order in ((0, 1), (1, 0)):
                what = "%s, the %s's object first, %s" % (tool, ("game", "port")[order[0]], "marked" if marked else "not marked")
                link.find_tool = lambda wanted: tool if wanted == "objcopy" else find(wanted)
                try:
                    copies, _ = link.rename_objects([ROOT / keys[i] for i in order], [keys[i] for i in order], tables, names,
                                                    rdir / "objects", 1, weaken if marked else None)
                finally:
                    link.find_tool = find
                kind = dict((n, t) for n, t, _ in link.read_symbols(copies[order.index(0)]))[names[name]]
                image = rdir / "replaced.elf"
                image.unlink(missing_ok=True)
                q = link.run(drv + ["-no-pie", "-o", rel(image)] + [rel(c) for c in copies] + ["-Wl,--allow-multiple-definition"])
                if q.returncode or not image.exists():
                    print("FAIL replaced: %s: the link failed: %s" % (what, q.stderr[-500:]))
                    return 1
                said = subprocess.run([str(image)], capture_output=True, text=True, timeout=30, stdin=subprocess.DEVNULL).stdout.strip()
                table = [list(r[:6]) for r in rows]
                count = link.replaced_in_image(image, table, tables, port_built, unlink)
                ours = marked or order[0] == 1
                if kind != ("W" if marked else "T") or said != "port test: replaced %s" % ("101 40" if ours else "2 7") or \
                        count != ours or table[0][7].startswith("the port's") != ours:
                    print("FAIL replaced: %s: the game's definition is %s, the program says %r, the count is %d of 1, %s" % (
                        what, kind, said, count, table[0][6:]))
                    return 1
    print("ok   replaced: a port file's function in the place of the game's with a decorated name: the program calls it in either "
          "order of the objects, with %s, and is counted so; without the mark the first one is taken" % " and with ".join(tools))
    return 0


def check_runtime(link, compile_cmd, out, drv, asm, compiler, ms_names):
    """The game's C runtime calls (port/link.py's game_runtime_plan and
    --count-calls): a game file (RUNTIME_GAME) calls each name
    port/link/game_runtime.c defines, and port/link.py's plan points its
    calls at the file's definitions. Linked so and run, each call must
    give the meaning the game relies on, with the stack pointer the same
    after it, and the game object's copy must name none of them plainly;
    the names no run reaches must each give the host library's own result
    (RUNTIME_HOST, built as the port's C files are and linked beside).
    Then the same link with --count-calls' entries in front: port/link.py's
    reader must take each name's count as the program says it called it.
    The number of failures (0 or 1)."""
    import time as _time
    def rel(p):
        return os.path.relpath(p, ROOT)
    rdir = out / "runtime"
    if rdir.exists():
        shutil.rmtree(rdir)
    rdir.mkdir(parents=True)
    game, gobj = rdir / "runtime-game.cpp", rdir / "runtime-game.o"
    game.write_text(RUNTIME_GAME)
    # a Linux-named build (GCC, clang's linux target): the game file's tests
    # of that build's own names, and game_runtime.c's part for them, as
    # port/link.py turns it on (game_runtime_defines)
    linux_defs = [] if ms_names else [link.GAME_RUNTIME_LINUX_DEFINE]
    q = link.run(list(compile_cmd) + (["-DPORT_TEST_LINUX_NAMES"] if linux_defs else []) +
                 ["-c", "-o", rel(gobj), rel(game)])
    if q.returncode != 0:
        print("FAIL runtime: the game file does not compile: %s" % q.stderr[-500:])
        return 1
    src = ROOT / "port" / "link" / "game_runtime.c"
    pobj = rdir / "game_runtime.o"
    # built as port/link.py builds the port's C files (build_port_sources),
    # in SSE2 arithmetic as its default --host-fp has them: the form whose
    # copy of a wrapper's arguments took them for 16-byte aligned (the
    # host reference file below keeps the plain command, x87's: it is the
    # test's own, called from the game file's 4-byte-aligned stack too)
    hcmd = link.folder_c_command("port/link") or (
        (["gcc", "-m32"] if compiler == "gcc" else ["clang", "--target=i686-linux-gnu"]) + link.PORT_C_FLAGS)
    pcmd = link.with_host_fp(hcmd, "sse")
    q = link.run(pcmd + linux_defs + ["-c", "-o", rel(pobj), rel(src)])
    if q.returncode != 0:
        print("FAIL runtime: port/link/game_runtime.c does not compile: %s" % q.stderr[-500:])
        return 1
    # the host library's own functions, the reference for the names no run reaches
    hsrc, hobj = rdir / "runtime-host.c", rdir / "runtime-host.o"
    hsrc.write_text(RUNTIME_HOST)
    q = link.run(hcmd + linux_defs + ["-c", "-o", rel(hobj), rel(hsrc)])
    if q.returncode != 0:
        print("FAIL runtime: the host reference file does not compile: %s" % q.stderr[-500:])
        return 1
    built = [{"file": rel(game), "status": "built", "object": rel(gobj)}]
    port_built = [{"file": rel(src), "status": "built", "object": rel(pobj)}]
    tables = dict((r["object"], link.read_symbols(ROOT / r["object"])) for r in built + port_built)
    defined = sorted(n[len(link.GAME_RUNTIME_PREFIX):] for n, t, size in tables[rel(pobj)]
                     if t in link.STRONG_TYPES and n.startswith(link.GAME_RUNTIME_PREFIX))
    host = link.Host()
    rows, renames = link.game_runtime_plan(tables, built, port_built, host)
    planned = dict((r[0], r) for r in rows)
    named = set(n for n, t, size in tables[rel(gobj)] if t in link.UNDEF_TYPES)
    # the names the game file reaches only through its compiler's own code
    # may be missing from a Linux-named build's object: atexit (that build
    # registers a static object's destructor through __cxa_atexit) and
    # memcpy (GCC copies the aggregate inline); the port's compiler calls
    # both, as the game's objects do
    own_code = {"atexit": "a static object's destructor registers through __cxa_atexit there",
                "memcpy": "the compiler copies the aggregate inline"}
    if compiler == "gcc":
        # GCC expands port/compat/math.h's inline float form (floor in
        # double), as the port's compiler does; clang's linux target calls
        # the library's floorf
        own_code["floorf"] = "GCC expands port/compat/math.h's inline float form, floor in double"
    absent = [n for n in defined if n not in named]
    tested = [n for n in defined if n in named]
    wrong = [n for n in tested if planned.get(n, [None] * 5)[4] != rel(src)]
    if not defined or wrong or any(n not in own_code or ms_names for n in absent):
        print("FAIL runtime: port/link/game_runtime.c defines %s; the game file names %s; the plan points %s "
              "elsewhere" % (defined, sorted(set(defined) & named), wrong))
        return 1

    def linked(mode, extra_objs, maps):
        objects = [gobj, pobj, hobj] + extra_objs
        keys = [rel(o) for o in objects]
        tabs = dict((k, link.read_symbols(ROOT / k)) for k in keys)
        names, _ = link.link_name_map(tabs)
        objects, _ = link.rename_objects(objects, keys, tabs, names, rdir / ("objects-" + mode), 1, None, maps)
        image = rdir / ("runtime-%s.elf" % mode)
        q = link.run(drv + ["-no-pie", "-o", rel(image)] + [rel(o) for o in objects])
        if q.returncode != 0 or not image.exists():
            return None, objects, "the %s link failed: %s" % (mode, q.stderr[-500:])
        return image, objects, ""

    def results(text):
        got = {}
        for line in text.splitlines():
            m = re.match(r"^(\w+) (ok|FAIL) calls (\d+) sp (same|differs)(?: (.*))?$", line)
            if m:
                got[m.group(1)] = (m.group(2), int(m.group(3)), m.group(4), (m.group(5) or "").strip())
        return got

    # the plan's link: the game object's calls go to the port's definitions
    image, objects, why = linked("defined", [], renames)
    if image is None:
        print("FAIL runtime: " + why)
        return 1
    left = sorted(n for n, t, size in link.read_symbols(objects[0]) if t in link.UNDEF_TYPES and n in tested)
    t_run = _time.time()
    r = subprocess.run([str(image)], capture_output=True, timeout=30, stdin=subprocess.DEVNULL, cwd=str(rdir))
    text = r.stdout.decode("latin-1")
    got = results(text)
    bad = []
    for n in tested:
        g = got.get(n)
        if g is None or g[0] != "ok" or g[2] != "same":
            bad.append("%s: %s" % (n, g))
    if "time" in tested and got.get("time"):
        try:
            if abs(int(got["time"][3].split()[0]) - t_run) > 10:
                bad.append("time: %s, the host's clock says %d" % (got["time"][3], t_run))
        except ValueError:
            bad.append("time: %r" % (got["time"][3],))
    # printf: the game's call and the host's each wrote the line, through the host's standard output
    if "printf" in tested and text.count("runtime printf says halo\n") != 2:
        bad.append("printf: the line written %d times (expected twice)" % text.count("runtime printf says halo\n"))
    if ("atexit" in tested or "__cxa_atexit" in tested) and \
            re.findall(r"atexit ran (\w+)", text) != ["second", "first"]:
        bad.append("atexit: the destructors ran %s (expected second, then first)" % re.findall(
            r"atexit ran (\w+)", text))
    if r.returncode != 0 or "done" not in text or bad or left:
        print("FAIL runtime: exit %d; %s%s" % (r.returncode, "; ".join(bad) or "no line bad",
                                             "; the game object's copy still names %s" % left if left else ""))
        return 1

    # --count-calls: an entry in front of every C runtime name the game file calls
    cs, co = rdir / "count-calls.s", rdir / "count-calls.o"
    cs.write_text(link.count_calls_text(rows))
    q = link.run(asm + ["-c", "-o", rel(co), rel(cs)])
    if q.returncode != 0:
        print("FAIL runtime: the counting entries do not assemble: %s" % q.stderr[-500:])
        return 1
    cmaps = {rel(gobj): dict((r[0], link.COUNT_PREFIX + r[0]) for r in rows)}
    cimage, cobjects, why = linked("counted", [co], cmaps)
    if cimage is None:
        print("FAIL runtime: " + why)
        return 1
    addr = link.symbol_address(cimage, link.COUNT_TABLE)
    counters = {"address": addr, "count": len(rows)} if addr is not None else None
    status, outs, errs = link.run_image(cimage, rdir, 20, env={"PORT_TEST_LINGER": "1"}, counters=counters)
    cgot = results(outs)
    counts = counters.get("counts") if counters else None
    if status != 0 or counts is None:
        print("FAIL runtime: the counted run: exit %s, counters %s" % (status, "read" if counts else "not read"))
        return 1
    bad = []
    for i, r in enumerate(rows):
        if r[0] in tested:
            want = cgot.get(r[0], (None, None))[1]
            if counts[i] != want or cgot[r[0]][0] != "ok":
                bad.append("%s counted %d, called %s" % (r[0], counts[i], want))
    if bad:
        print("FAIL runtime: " + "; ".join(bad))
        return 1
    for n in tested:
        g = got[n]
        print("ok   runtime: %-8s through port/link/game_runtime.c, %d call%s, the stack pointer the same%s; "
              "counted %d" % (n, g[1], "" if g[1] == 1 else "s", " (%s)" % g[3] if g[3] else "",
                              counts[[r[0] for r in rows].index(n)]))
    for n in absent:
        print("ok   runtime: %-8s not named by this Linux-named build's game object (%s)" % (n, own_code[n]))
    print("ok   runtime: %d names port/link/game_runtime.c defines, each the game object's call (none left plain "
          "in its copy); %d C runtime names the game file calls counted by --count-calls's entries, read by "
          "the run's reader" % (len(tested), len(rows)))
    return 0


def check_reach(link, compile_cmd, out, compiler):
    """port/link/reach.py's list for REACH_SOURCES is REACH_EXPECTED, each
    row naming the access in the other file and the call that leads there,
    and after_global tells a neighbour the game had from one it did not.
    The number of failures (0 or 1)."""
    bad = []
    # five bytes at g_401000, then what the game had at +8 and something else at +12
    image = [(0x1000, 4, "?g_401000@@3JA"), (0x1008, 4, "?g_401008@@3JA"), (0x100c, 4, "?g_402000@@3JA")]
    for reached, want in ((12, True), (16, False), (8, False)):
        if link.after_global(image, "?g_401000@@3JA", 4, reached)[0] != want:
            bad.append("after_global to %d: %s" % (reached, link.after_global(image, "?g_401000@@3JA", 4, reached)))
    said = "its list needs clang and is not checked with this compiler"
    if compiler == "clang":
        rdir = out / "reach"
        rdir.mkdir(exist_ok=True)
        commands = []
        for name, text in sorted(REACH_SOURCES.items()):
            (rdir / (name + ".cpp")).write_text(text)
            commands.append((os.path.relpath(rdir / (name + ".cpp"), ROOT), list(compile_cmd)))
        rows, note = link.reach_rows(commands, rdir, 2)
        if rows is None:
            print("FAIL reach: " + note)
            return 1
        found = set((r[0], r[1], re.search(r"port_test_\w+?(?=@|\(|v$|i$|$)", r[3]).group(0),
                     (re.search(r"port_test_(?:head|own|flat)", r[4]) or re.match(".*", r[4])).group(0), r[5], r[6])
                    for r in rows)
        if found != REACH_EXPECTED:
            bad.append("missing %s, not expected %s" % (sorted(REACH_EXPECTED - found), sorted(found - REACH_EXPECTED)))
        if not all("callee.cpp:" in r[7] and ("caller.cpp:" in r[8] or r[8] == "its own code" and r[1] == "read") for r in rows):
            bad.append("places: %s" % [r[7:] for r in rows])
        said = "%d of %d short variables listed (%s), none of the right size, none reached at an offset known only " \
            "when the program runs and none through a pointer that is set again" % (
            len(found & REACH_EXPECTED), len(REACH_EXPECTED), ", ".join("%s %d of %d" % (f[3], f[5], f[4]) for f in sorted(found)))
    if bad:
        print("FAIL reach: " + "; ".join(bad))
        return 1
    print("ok   reach: %s; a global's neighbours held to the game's addresses" % said)
    return 0


def check_game_reach(link, probe, args, out):
    """port/link/reach.py over every game file (src/*.cpp) with port/link.py's
    game command for this compiler and target (--reach's list, without the
    port's own files), held to port/link/reach_known.tsv: a variable the list
    lacks, or one reached farther than it says, fails the check; a listed one
    gone or of another size is said. The number of failures (0 or 1)."""
    if args.no_game_reach:
        print("ok   gamereach: not run (--no-game-reach)")
        return 0
    if args.compiler != "clang" or "msvc" not in args.target:
        print("ok   gamereach: checked with the port's compiler (clang, an msvc target) only, whose list "
              "port/link/reach_known.tsv is; not with %s" % (
                  "GCC" if args.compiler != "clang" else "clang's target " + args.target))
        return 0
    known = link.read_reach_known()
    if known is None:
        print("FAIL gamereach: no %s in this tree" % link.REACH_KNOWN_FILE)
        return 1
    ns = argparse.Namespace(compiler=args.compiler, target=args.target, std=None, cc=None, host_headers=False,
                            game_build=False, no_game_build=False, game_opt=None, define=[], flag=[],
                            port_flags=False, ms_native=False)
    syntax_cmd, source = link.game_command(ns, probe)
    cmd = [c for c in syntax_cmd if c != "-fsyntax-only"]
    files = link.expand_files(["src/*.cpp"])
    rdir = out / "game-reach"
    rdir.mkdir(exist_ok=True)
    t0 = time.monotonic()
    rows, note = link.reach_rows([(f, list(cmd)) for f in files], rdir, args.jobs)
    if rows is None:
        print("FAIL gamereach: port/link/reach.py gave no list (%s)" % note)
        return 1
    drows = link.reach_demangled(rows)
    words, state = link.reach_against_known(drows, known, set(files))
    with open(rdir / "reach.tsv", "w") as f:
        f.write("kind\taccess\tfile\tfunction\tvariable\tsize\treached\tat\tcalls\tin the known list\n")
        for d, word in zip(drows, words):
            f.write("\t".join(d[:5] + (str(d[5]), str(d[6])) + d[7:9] + (word,)) + "\n")
    m = re.search(r"(\d+) files read, (\d+) not", note)
    unread = int(m.group(2)) if m else None
    bad = []
    names_said, names_new = link.signature_report(rdir, True)
    if not names_said:
        bad.append("port/link/reach.py left no list of the names the files disagree about")
    elif names_new:
        bad.append(names_said)
    if unread != 0:
        bad.append("%s of %d game files not read (%s)" % (unread if unread is not None else "some", len(files), note))
    for d, word in zip(drows, words):
        if state.get(link.reach_key(d[0], d[2], d[3], d[4])) in ("new", "farther") and \
                not word.startswith("listed"):
            bad.append("%s %s %s in %s (%s): %d bytes, reached to %d at %s, %s" % (
                word.split(":")[0].split(" (")[0], d[0], d[4], link.bare_name(d[3]), d[2], d[5], d[6], d[7],
                d[8]))
    said = "%d rows for %d variables over %d game files (%s, %s; %.0f s; %s)" % (
        len(drows), len(set(link.reach_key(d[0], d[2], d[3], d[4]) for d in drows)), len(files),
        args.target, source, time.monotonic() - t0, note)
    if bad:
        print("FAIL gamereach: %s; %s" % (link.reach_known_note(state, known), "; ".join(bad[:12])))
        print("     gamereach: %s; the list: %s" % (said, os.path.relpath(rdir / "reach.tsv", ROOT)))
        return 1
    print("ok   gamereach: %s; %s" % (link.reach_known_note(state, known), said))
    print("ok   gamereach: %s" % names_said)
    return 0


def check_loops(link, compile_cmd, out, compiler):
    """port/link/loops.py's list for LOOPS_SOURCE, unoptimised, at -O2 and
    with --game-opt 2's flags, and what compare_loops makes of the first
    two. The number of failures (0 or 1)."""
    def rel(p):
        return os.path.relpath(p, ROOT)
    ldir = out / "loops"
    ldir.mkdir(exist_ok=True)
    src = ldir / "loops.cpp"
    src.write_text(LOOPS_SOURCE)
    got, rows_of = {}, {}
    for mode, flags in (("plain", []), ("o2", ["-O2"]), ("game", ["-O2"] + link.GAME_OPT_FLAGS[compiler])):
        obj = ldir / ("loops-%s.o" % mode)
        q = link.run(list(compile_cmd) + flags + ["-c", "-o", rel(obj), rel(src)])
        if q.returncode != 0:
            print("FAIL loops: the %s file does not compile: %s" % (mode, q.stderr[-500:]))
            return 1
        rows, note = link.loop_rows([(rel(src), rel(obj))], ldir, 1)
        if rows is None:
            print("FAIL loops: the %s object's list: %s" % (mode, note))
            return 1
        rows_of[mode] = rows
        got[mode] = dict((re.search(r"port_test_(waits|bare_wait|endless|last|sum)", r[2]).group(1), r[0]) for r in rows)
    with open(ldir / "loops.tsv", "w") as f:
        f.write("kind\tfile\tfunction\tmangled\tat\tinstructions\tlisting\n")
        f.write("".join("\t".join((r[0], r[1], r[2], r[2]) + r[3:]) + "\n" for r in rows_of["plain"]))
    line, details = link.compare_loops(ldir / "loops.tsv", rows_of["o2"])
    said = sorted((d.split("\t")[0], re.search(r"port_test_(\w+?)\b", d.split("\t")[2]).group(1)) for d in details)
    bad = []
    if got["plain"] != {"waits": "wait", "bare_wait": "wait", "endless": "endless"}:
        bad.append("unoptimised: %s" % got["plain"])
    # none of the GCC flags tried keeps the first wait's read (GAME_OPT_FLAGS): its list says so
    if got["game"].get("waits") != ("wait" if compiler == "clang" else "endless") or \
            got["game"].get("endless") != "endless" or \
            set(got["game"]) & {"last", "sum"}:
        bad.append("with --game-opt 2's flags: %s" % got["game"])
    # what plain -O2 does is the compiler's own choice; the port's compiler
    # (clang) folds the wait, and drops the endless loop unless the command
    # says -fno-finite-loops (port/probe.py's CLANG_COMMON does); GCC may do
    # neither
    keeps_endless = "-fno-finite-loops" in compile_cmd
    if compiler == "clang" and (got["o2"].get("waits") != "endless" or
                                ("endless" in got["o2"]) != keeps_endless):
        bad.append("at -O2: %s" % got["o2"])
    want = {("wait now endless", "waits")} | (set() if keeps_endless else {("endless loop gone", "endless")})
    if compiler == "clang" and not want <= set(said):
        bad.append("compared: %s" % said)
    kept_said = loops_kept(ldir, bad)
    if bad:
        print("FAIL loops: " + "; ".join(bad))
        return 1
    print("ok   loops: unoptimised %s; at -O2 %s (%s); with --game-opt 2's flags %s; the list walk and the "
          "counted loop never listed; %s" % (tuple(
              ", ".join("%s %s" % kv for kv in sorted(g.items())) if isinstance(g, dict) else g
              for g in (got["plain"], got["o2"], line, got["game"])) + (kept_said,)))
    return 0


def loops_kept(ldir, bad):
    """--kept of port/link/loops.py (what a --reuse link asks for), on
    check_loops's three objects: read once, then taken from the file, and
    read again when an object, or the file itself, is not what it was. The
    rows are the same each time. The words for the check's line; what is
    wrong goes to bad."""
    spec = importlib.util.spec_from_file_location("loops", ROOT / "port" / "link" / "loops.py")
    loops = sys.modules["loops"] = importlib.util.module_from_spec(spec)      # its pool finds it by its file's name
    sys.path.append(str(ROOT / "port" / "link"))
    spec.loader.exec_module(loops)
    kept, objects = ldir / "kept.json", [ldir / ("loops-%s.o" % m) for m in ("plain", "o2", "game")]
    kept.unlink(missing_ok=True)

    def rows_and_held(of, **more):
        found, held = loops.scan(of, 1, **more)
        return [[list(map(str, r)) for r in rows] + [gave_up] for _, rows, gave_up in found], held
    want = rows_and_held(objects)[0]
    changed = ldir / "loops-changed.o"
    changed.write_bytes(objects[1].read_bytes())
    of = [objects[0], changed, objects[2]]
    steps = [("the first time", 0, want, None),
             ("again", 3, want, None),
             ("one object changed", 2, [want[0], want[0], want[2]],
              lambda: changed.write_bytes(objects[0].read_bytes() + bytes(1))),
             ("the file cut short", 0, [want[0], want[0], want[2]],
              lambda: kept.write_text(kept.read_text()[:-20]))]
    for what, held_want, rows_want, change in steps:
        if change:
            change()
        rows, held = rows_and_held(of, kept=kept)
        if held != held_want or rows != rows_want:
            bad.append("--kept, %s: %d of 3 objects taken from the file (%d expected), the rows %s" % (
                what, held, held_want, "the same" if rows == rows_want else "not the same"))
    return "--kept: an unchanged object is not read again (3 of 3, 2 of 3 with one changed), the rows the same"


def check_standin(link, compile_cmd, out, drv, rename):
    """--stand-in: a made-up stand-ins file of port/link/stand_ins.cpp's
    form (STANDIN_FILE; the tree's offers none), its names read as link.py reads the tree's, compiled
    with and without its stand-in asked as link.py compiles that file, and
    linked with a game file that defines the global and with
    port/link/start.cpp. The tree's own file offers no stand-in whose
    global the game source fills itself; a name no file offers and the game
    fills in no build is refused before anything is built; and the retired
    g_484b38 is not refused (where the tree's game source fills it itself).
    The number of failures (0 or 1)."""
    def rel(p):
        return os.path.relpath(p, ROOT)
    fake = out / "standin-root"
    if fake.exists():
        shutil.rmtree(fake)
    stand = fake / link.STAND_INS_FILE
    stand.parent.mkdir(parents=True)
    stand.write_text(STANDIN_FILE)
    offered = link.stand_ins_offered(fake)
    if offered != [STANDIN_NAME]:
        print("FAIL standin: the made-up stand-ins file offers %s, not %s" % (offered, STANDIN_NAME))
        return 1
    (out / "standin-game.cpp").write_text(STANDIN_SOURCE)
    game, start = out / "standin-game.o", out / "standin-start.o"
    for src, obj in ((out / "standin-game.cpp", game), (ROOT / "port" / "link" / "start.cpp", start)):
        q = link.run(list(compile_cmd) + ["-c", "-o", rel(obj), rel(src)])
        if q.returncode != 0:
            print("FAIL standin: %s does not compile: %s" % (rel(src), q.stderr[-500:]))
            return 1
    got = {}
    for mode, names in (("asked", [STANDIN_NAME]), ("not", [])):
        ns = type("args", (), {"stand_in": names})()
        obj = out / ("standin-%s.o" % mode)
        defines = link.stand_in_defines(ns, link.STAND_INS_FILE)
        if link.stand_in_defines(ns, "port/link/start.cpp"):
            print("FAIL standin: the stand-in macros reach a file other than %s" % link.STAND_INS_FILE)
            return 1
        q = link.run(list(compile_cmd) + defines + ["-c", "-o", rel(obj), rel(stand)])
        if q.returncode != 0:
            print("FAIL standin: the made-up %s (%s) does not compile: %s" % (link.STAND_INS_FILE, mode,
                                                                            q.stderr[-500:]))
            return 1
        defined = [n for n, t, size in link.read_symbols(obj) if t not in link.UNDEF_TYPES and t not in "tbdr"]
        objects = [start, game, obj]
        if rename:
            keys = [rel(o) for o in objects]
            tables = dict((k, link.read_symbols(ROOT / k)) for k in keys)
            nmap, _ = link.link_name_map(tables)
            if nmap:
                objects, _ = link.rename_objects(objects, keys, tables, nmap, out / ("standin-objects-" + mode), 1)
        image = out / ("standin-%s.elf" % mode)
        q = link.run(drv + ["-no-pie", "-o", rel(image)] + [rel(o) for o in objects])
        if q.returncode != 0 or not image.exists():
            print("FAIL standin: the %s link failed: %s" % (mode, q.stderr[-500:]))
            return 1
        r = subprocess.run([str(image)], capture_output=True, timeout=30, stdin=subprocess.DEVNULL)
        text = r.stdout.decode("latin-1")
        got[mode] = (r.returncode, link.STAND_IN_LINE_RE.findall(text),
                     [l for l in text.splitlines() if l.startswith("port test:")], defined)
    shutil.rmtree(fake)
    asked, notasked = got["asked"], got["not"]
    want = ["port test: record set, data null, size 0, active 0"]
    if asked[0] != 0 or len(asked[1]) != 1 or STANDIN_NAME not in asked[1][0] or asked[2] != want:
        print("FAIL standin: asked: exit %s, stand-in lines %s, the game saw %s (expected exit 0, one line "
              "naming %s, %s)" % (asked[0], asked[1], asked[2], STANDIN_NAME, want))
        return 1
    if notasked[0] != 0 or notasked[1] or notasked[2] != ["port test: record null"] or notasked[3]:
        print("FAIL standin: not asked: exit %s, stand-in lines %s, the game saw %s, the object defines %s "
              "(expected exit 0, none, the pointer null, nothing)" % notasked)
        return 1
    # the tree's own file: no stand-in whose global the game source fills
    # itself (a block goes once the game answers its question)
    tree = link.stand_ins_offered()
    answered = sorted(link.stand_in_elsewhere(tree, True)) if hasattr(link, "stand_in_elsewhere") else []
    if answered:
        print("FAIL standin: %s still offers %s, whose global the game source fills itself (%s)" % (
            link.STAND_INS_FILE, ", ".join(answered), link.stand_in_elsewhere(answered, True)))
        return 1
    p = subprocess.run([sys.executable, str(ROOT / "port" / "link.py"), "--stand-in", "port_test_none",
                        "--tag", "link-test-standin"], capture_output=True, text=True, timeout=60)
    if p.returncode == 0 or "not offered" not in p.stderr:
        print("FAIL standin: an unoffered name was not refused (exit %d: %s)" % (p.returncode, p.stderr[-300:]))
        return 1
    # the retired stand-in: refused by no link while the game source fills
    # its global itself (the early check passes it; --check-tools stops
    # there, before anything is built)
    retired = "not checked: this tree's game source does not fill g_484b38 itself"
    if hasattr(link, "stand_in_elsewhere") and link.stand_in_elsewhere(["g_484b38"], True) and \
            "g_484b38" not in tree:
        p = subprocess.run([sys.executable, str(ROOT / "port" / "link.py"), "--stand-in", "g_484b38", "--check-tools",
                            "--tag", "link-test-standin"], capture_output=True, text=True, timeout=120)
        if "not offered" in p.stderr or (ROOT / "build" / "port" / "link-test-standin").exists():
            print("FAIL standin: --stand-in g_484b38 (retired; the game source fills it) was refused or made a "
                  "folder (exit %d: %s)" % (p.returncode, p.stderr[-300:]))
            return 1
        retired = "the retired g_484b38 is not refused (the game source fills it: %s)" % \
            link.stand_in_elsewhere(["g_484b38"], True)["g_484b38"]
    print("ok   standin: asked, a made-up stand-ins file's global points at a zero-filled record when the game's "
          "main runs and the run says so (%s); not asked, the object defines nothing and the pointer stays null; "
          "the tree's file offers %s, none the game fills itself; an unoffered name is refused; %s" % (
              asked[1][0][:40], ", ".join(tree) or "no stand-in", retired))
    return 0


# where the game source fills a stand-in's global itself: a
# made-up root's game files, each {file: text}; the record's form is the
# one src/havok_service_registration.cpp's GAME_BUILD block gives the physics
# library's list of services
STANDOWN_RECORD = "s_havok_registration g_made_up = { create, 0, (c_sized_reference_base **)&g_484b38 };\n"
STANDOWN_LOOKALIKES = (
    "// a record { create, 0, &g_484b38 } in a comment\n/* &g_484b38 */\nchar const *text = \"&g_484b38\";\n"
    "char const letter = '&';\nvoid a()\n{\n\tif (b && g_484b38) c();\n\tif (b&&g_484b38) c();\n"
    "\tlong *size = &g_484b38->size;\n\tvoid *first = &g_484b38[0];\n\tvoid *other = &g_484b38_other;\n}\n")


def check_stand_in_own(link, out):
    """--stand-in where the game source fills the global itself
    (port/link.py's stand_in_own_answers, the rule of port/window/demo.py's
    own_answers): in a made-up root, a start-up registration's record that
    takes the global's address is found with its file and line in src/*.cpp
    and include/*.h; comments, strings, a logical and, a field's or an
    element's address through it and a longer name are not; a record inside
    '#if GAME_BUILD' counts only in a link that defines it, one inside
    '#if !GAME_BUILD' only in one that does not, one inside '#if 0' never,
    and one in a source file the link does not build never; the words name
    the place; game_build_defined reads the command's defines;
    stand_in_choice keeps, leaves out or refuses each name by the rule and
    stand_in_elsewhere finds the place in either build. And
    this tree's own answer, said (g_484b38). The number of failures (0 or 1)."""
    if not hasattr(link, "stand_in_own_answers"):
        print("FAIL standown: port/link.py has no stand_in_own_answers")
        return 1
    root = out / "standown"
    if root.exists():
        shutil.rmtree(root)
    (root / "src").mkdir(parents=True)
    (root / "include").mkdir()
    fails = []

    def own(game_build, files=None):
        return link.stand_in_own_answers(["g_484b38"], game_build, files, root=root)

    def lay(files):
        for d in ("src", "include"):
            for p in (root / d).iterdir():
                p.unlink()
        for name, text in files.items():
            (root / name).write_text(text)

    record_here = "src/b.cpp:3"
    cases = (
        ("look-alikes only", {"src/a.cpp": STANDOWN_LOOKALIKES}, None, {}, {}),
        ("a record", {"src/a.cpp": STANDOWN_LOOKALIKES, "src/b.cpp": "// made up\n\n" + STANDOWN_RECORD}, None,
         {"g_484b38": record_here}, {"g_484b38": record_here}),
        ("a record in a header, with a scope", {"include/made_up.h": "void *made_up = (void *)& ::g_484b38;\n"},
         None, {"g_484b38": "include/made_up.h:1"}, {"g_484b38": "include/made_up.h:1"}),
        ("inside #if GAME_BUILD", {"src/b.cpp": "#if GAME_BUILD\n\n" + STANDOWN_RECORD + "#endif\n"}, None,
         {"g_484b38": record_here}, {}),
        ("inside #if !GAME_BUILD", {"src/b.cpp": "#if !GAME_BUILD\n\n" + STANDOWN_RECORD + "#endif\n"}, None,
         {}, {"g_484b38": record_here}),
        ("in #if GAME_BUILD's #else", {"src/b.cpp": "#if GAME_BUILD\nint x;\n#else\n" + STANDOWN_RECORD +
                                       "#endif\n"}, None, {}, {"g_484b38": "src/b.cpp:4"}),
        ("inside #if 0", {"src/b.cpp": "#if 0\n\n" + STANDOWN_RECORD + "#endif\n"}, None, {}, {}),
        ("a source file the link does not build", {"src/b.cpp": "// made up\n\n" + STANDOWN_RECORD},
         ["src/a.cpp"], {}, {}),
        ("a source file the link builds", {"src/b.cpp": "// made up\n\n" + STANDOWN_RECORD},
         ["src/a.cpp", "src/b.cpp"], {"g_484b38": record_here}, {"g_484b38": record_here}),
    )
    for what, files, linked, with_gb, without_gb in cases:
        lay(files)
        got = (own(True, linked), own(False, linked))
        if got != (with_gb, without_gb):
            fails.append("%s: %r with GAME_BUILD, %r without (expected %r, %r)" % (what, got[0], got[1], with_gb,
                                                                                    without_gb))
    lay({"src/b.cpp": "// made up\n\n" + STANDOWN_RECORD})
    words = link.stand_in_own_lines(own(True), True)
    if len(words) != 1 or not words[0].startswith("--stand-in g_484b38: ") or record_here not in words[0] or \
            "GAME_BUILD=1" not in words[0] or "no block of its own" not in words[0] or "left out" not in words[0] or \
            "retired" not in words[0]:
        fails.append("the words: %r" % words)
    # what the link does with each name (stand_in_choice), the
    # place in either build (stand_in_elsewhere) and the words for a retired
    # stand-in the game does not fill in this link
    if hasattr(link, "stand_in_choice"):
        lay({"src/b.cpp": "#if GAME_BUILD\n\n" + STANDOWN_RECORD + "#endif\n"})
        own_gb, own_no = own(True), own(False)
        el_gb = link.stand_in_elsewhere(["g_484b38", "g_none"], True, root=root)
        el_no = link.stand_in_elsewhere(["g_484b38", "g_none"], False, root=root)
        where = "src/b.cpp:3, GAME_BUILD=1"
        if el_gb != {"g_484b38": where} or el_no != {"g_484b38": where}:
            fails.append("stand_in_elsewhere: %r with GAME_BUILD first, %r without" % (el_gb, el_no))
        choice = link.stand_in_choice
        picks = (
            ("asked twice, one offered, one the game fills, one nowhere",
             choice(["g_484b38", "g_offered", "g_484b38", "g_none"], ["g_offered"], own_gb, {}),
             (["g_offered"], ["g_484b38"], ["g_none"])),
            ("offered, and the game fills it in this link", choice(["g_484b38"], ["g_484b38"], own_gb, {}),
             ([], ["g_484b38"], [])),
            ("offered, the game fills it only in the other build", choice(["g_484b38"], ["g_484b38"], own_no, el_no),
             (["g_484b38"], [], [])),
            ("retired (not offered), the game fills it only in the other build", choice(["g_484b38"], [], own_no,
                                                                                        el_no),
             ([], ["g_484b38"], [])),
            ("not offered, filled nowhere", choice(["g_484b38"], [], {}, {}), ([], [], ["g_484b38"])),
        )
        for what, got, want in picks:
            if got != want:
                fails.append("stand_in_choice, %s: %r (expected %r)" % (what, got, want))
        away = link.stand_in_own_lines(own_no, False, [], el_no)
        here_words = link.stand_in_own_lines(own_gb, True, ["g_484b38"])
        if len(away) != 1 or not away[0].startswith("--stand-in g_484b38: left out: ") or "retired" not in away[0] \
                or where not in away[0] or "without GAME_BUILD" not in away[0] or "nothing fills it" not in away[0]:
            fails.append("the words for a retired stand-in the game does not fill in this link: %r" % away)
        if len(here_words) != 1 or "retired" in here_words[0] or "src/b.cpp:3" not in here_words[0]:
            fails.append("the words for an offered stand-in the game fills: %r" % here_words)
    if link.stand_in_own_answers([], True, root=root) != {}:
        fails.append("no name asked still found something")
    defined = [(c, link.game_build_defined(c)) for c in
               (["-DGAME_BUILD=1"], ["-DGAME_BUILD"], ["-DGAME_BUILD=0"], ["-DGAME_BUILD=1", "-UGAME_BUILD"], [],
                ["-DGAME_BUILD_OTHER=1"])]
    if [d for _, d in defined] != [True, True, False, False, False, False]:
        fails.append("game_build_defined: %r" % defined)
    shutil.rmtree(root)
    here = (link.stand_in_elsewhere(["g_484b38"] + [n for n in link.stand_ins_offered() if n != "g_484b38"], True)
            if hasattr(link, "stand_in_elsewhere") else link.stand_in_own_answers(link.stand_ins_offered(), True))
    if fails:
        print("FAIL standown: " + "; ".join(fails))
        return 1
    print("ok   standown: a start-up registration's record that takes a stand-in global's address is found with "
          "its place (src/*.cpp, include/*.h), look-alikes are not, the #if GAME_BUILD, #if !GAME_BUILD, #else "
          "and #if 0 parts and the link's files are followed, and the words name the place; each name asked is "
          "kept, left out or refused by the rule; this tree's game source fills %s" % (
              ", ".join("%s itself (%s)" % kv for kv in sorted(here.items())) or
              "none of the stand-ins' globals (and not the retired g_484b38) itself"))
    return 0


def check_files(link, out, cc):
    """port/link.py's file trace: a traced run of FILES_SOURCE in a fresh
    drive root lists, by drive, the file on d: (two opens), the missing one
    (a failed open) and the one written on z:. Skipped without strace. The
    number of failures (0 or 1)."""
    if not (link.find_tool("strace") or link.shutil.which("strace")):
        print("skip files: strace is not installed")
        return 0
    def rel(p):
        return os.path.relpath(p, ROOT)
    src = out / "files.c"
    src.write_text(FILES_SOURCE)
    image = out / "files.elf"
    q = link.run(cc + ["-o", rel(image), rel(src)])
    if q.returncode != 0:
        print("FAIL files: the test program does not build: %s" % q.stderr[-500:])
        return 1
    root = out / "files-root"
    if root.exists():
        link.shutil.rmtree(root)
    (root / "d" / "maps").mkdir(parents=True)
    (root / "z").mkdir()
    (root / "d" / "maps" / "test.map").write_bytes(bytes(100))
    trace = out / "files-trace.txt"
    if trace.exists():
        trace.unlink()
    status, outs, err = link.run_image(image, out, 20, [str(root / "d" / "maps" / "test.map"),
                                                         str(root / "d" / "maps" / "missing.map"),
                                                         str(root / "z" / "out.bin")],
                                       env={"HALO2_PORT_ROOT": str(root)}, trace=trace)
    rows, other = link.traced_files(trace, root)
    want = [("d", "maps/test.map", 2, 0, 0, "", 100, "file"), ("d", "maps/missing.map", 1, 1, 0, "ENOENT", -1,
                                                                    "missing"),
            ("z", "out.bin", 1, 0, 1, "", 1, "file")]
    if status != 0 or rows != want:
        print("FAIL files: exit %s, traced %s, expected %s" % (status, rows, want))
        return 1
    print("ok   files: the traced run's opens by drive: %s (%d other host paths)" % (
        link.files_summary(rows), other))
    return 0


def check_progress(link, out):
    """port/link.py's progress readout: PROGRESS_SOURCE's counts read from
    the running program (frames presented 60, draw calls 7 from about
    0.2 s); then progress_summary's mixer line on made-up rows. The number
    of failures (0 or 1)."""
    def rel(p):
        return os.path.relpath(p, ROOT)
    src = out / "progress.c"
    src.write_text(PROGRESS_SOURCE)
    image = out / "progress.elf"
    cc = [f for f in (link.folder_c_command("port/graphics") or
                      ["clang", "--target=i686-linux-gnu"] + link.PORT_C_FLAGS) if f != "-c"]
    q = link.run(cc + ["-Iport/graphics", "-no-pie", "-o", rel(image), rel(src)])
    if q.returncode != 0:
        print("FAIL progress: the test program does not build: %s" % q.stderr[-500:])
        return 1
    fields, note = link.progress_fields(image, out)
    rows = []
    status, outs, err = link.run_image(image, out, 20, progress=(fields, rows))
    line, firsts = link.progress_summary(fields, rows)
    got = dict((f[0], (f[1], f[2])) for f in firsts)
    draws = got.get("draw calls", (None, 0))
    ok = status == 0 and got.get("frames presented", (None, 0))[1] == 60 and draws[1] == 7 and \
        draws[0] is not None and 0.05 < draws[0] < 1.5 and "mixer frame" in note
    mix = [("mixer frame", 0, "<Q")]
    moved = link.progress_summary(mix, [(0.0, [0]), (0.1, [20]), (0.5, [20]), (0.6, [5000])])[1][0][1]
    never = link.progress_summary(mix, [(0.0, [0]), (0.1, [20])])[1][0][1]
    # with the game's sound work calls counted, the game's sound update is
    # their first, and the mixer's first move (here the device's own clock,
    # before any work call) is only the mixer's
    work = mix + [(link.WORK_LABEL, 0, "<I")]
    wline, wfirsts = link.progress_summary(work, [(0.0, [0, 0]), (0.1, [20, 0]), (0.3, [900, 0]),
                                                  (0.8, [5000, 1]), (1.2, [9000, 3])])
    wok = wfirsts == [("mixer frame", 0.3, 9000), (link.WORK_LABEL, 0.8, 3)] and \
        "the game's sound update (its work call) first at 0.80 s, 3 calls by the end" in wline and \
        "the mixer first moved at 0.30 s, 9000 frames by the end" in wline and \
        "never called" in link.progress_summary(work, [(0.0, [0, 0]), (0.3, [900, 0])])[0]
    if not ok or moved != 0.6 or never is not None or not wok:
        print("FAIL progress: exit %s, %s (%s); mixer moved %s, never %s; with the work calls: %s %s" % (
            status, line, note, moved, never, wline, wfirsts))
        return 1
    print("ok   progress: %s (%s); the mixer line: first move at %.1f s, or none; with the game's sound work "
          "calls counted: %s" % (line, note, moved, wline))
    return 0


# check_work_call: a game file that calls the sound work call three times,
# 0.3 s apart, and then prints what the definition and the counting entry
# saw; the definition is a port-side file's. WORK is the call's name, read
# from port/sound as port/link.py reads it (sound_work_call)
WORK_GAME = r"""
// generated by port/link/link_test.py: a game file that calls the sound work call
extern "C" void __stdcall WORK(void);
extern "C" int __cdecl printf(const char *format, ...);
extern "C" int __cdecl usleep(unsigned long microseconds);
extern "C" long port_test_work_done;
extern "C" unsigned long port_test_work_counted __asm__("port_link_work_calls");
extern "C" int __cdecl port_test_work_main(int argc, char **argv) __asm__("main");
extern "C" int __cdecl port_test_work_main(int argc, char **argv)
{
	for (int i = 0; i < 3; i++)
	{
		usleep(300000);
		WORK();
	}
	usleep(300000);
	printf("work called 3 done %ld counted %lu\n", port_test_work_done, port_test_work_counted);
	return 0;
}
"""
WORK_PORT = r"""
// generated by port/link/link_test.py: the sound work call's definition, as a port file gives it
extern "C" long port_test_work_done;
long port_test_work_done = 0;
extern "C" void __stdcall WORK(void)
{
	port_test_work_done++;
}
"""


def check_work_call(link, compile_cmd, out, drv, asm):
    """The game's sound work call counted (port/link.py's work_call_plan):
    a game file (WORK_GAME) calls it and a port-side file (WORK_PORT)
    defines it, both built as game files. The plan's counting entry,
    assembled and put in front of the call in the link's copy of the game
    object (and in no other), must count each call and pass it on to the
    definition, and the progress reader must read the count while the
    program runs (the first at about 0.3 s, 3 by the end). A plan with no
    definition in the link puts no entry anywhere. The number of failures
    (0 or 1)."""
    def rel(p):
        return os.path.relpath(p, ROOT)
    work = link.sound_work_call()
    if not work:
        print("FAIL workcall: no function of %s has %s's call as its whole body" % (
            link.SOUND_FOLDER, link.SOUND_PUMP))
        return 1
    wdir = out / "work-call"
    if wdir.exists():
        shutil.rmtree(wdir)
    wdir.mkdir(parents=True)
    objs = []
    for name, text in (("work-game.cpp", WORK_GAME), ("work-port.cpp", WORK_PORT)):
        src, obj = wdir / name, wdir / (name[:-4] + ".o")
        src.write_text(text.replace("WORK", work))
        q = link.run(list(compile_cmd) + ["-c", "-o", rel(obj), rel(src)])
        if q.returncode != 0:
            print("FAIL workcall: %s does not compile: %s" % (name, q.stderr[-500:]))
            return 1
        objs.append(obj)
    keys = [rel(o) for o in objs]
    built = [{"file": keys[0], "status": "built", "object": keys[0]}]
    tables = dict((k, link.read_symbols(ROOT / k)) for k in keys)
    names, unlink = link.link_name_map(tables)
    none_text, none_maps, none_why = link.work_call_plan({keys[0]: tables[keys[0]]}, built, names, work)
    text, maps, name = link.work_call_plan(tables, built, names, work)
    if none_text is not None or none_maps or not text or list(maps) != [keys[0]]:
        print("FAIL workcall: the plan without a definition: %s (%s); with one: %s for %s" % (
            none_maps, none_why, maps, name))
        return 1
    ws, wo = wdir / "work-call.s", wdir / "work-call.o"
    # each character the link may put in place of '@' (an optimised build's
    # names hold '.', so its link takes the next): the entry assembles, its
    # jump naming that link name
    for ch in link.LINK_NAME_CHARS:
        other = dict((n, n.replace("@", ch)) for n in names) if names else {name: name + ch + "0"}
        otext = link.work_call_plan(tables, built, other, work)[0]
        oo = wdir / "work-call-other.o"
        ws.write_text(otext or "")
        q = link.run(asm + ["-c", "-o", rel(oo), rel(ws)])
        undef = [n for n, t, size in link.read_symbols(oo) if t in link.UNDEF_TYPES] if q.returncode == 0 else []
        if not otext or undef != [other[name]]:
            print("FAIL workcall: with '%s' in place of '@' the entry %s (names %s): %s" % (
                ch, "is not planned" if not otext else "names %s" % undef, other.get(name), q.stderr[-300:]))
            return 1
    ws.write_text(text)
    q = link.run(asm + ["-c", "-o", rel(wo), rel(ws)])
    if q.returncode != 0:
        print("FAIL workcall: the counting entry does not assemble: %s" % q.stderr[-500:])
        return 1
    keys.append(rel(wo))
    tables[rel(wo)] = link.read_symbols(wo)
    linked, note = link.rename_objects(objs + [wo], keys, tables, names, wdir / "link-objects", 1, None, maps)
    copy = dict((n, t) for n, t, size in link.read_symbols(linked[0]))
    port_copy = dict((n, t) for n, t, size in link.read_symbols(linked[1]))
    image = wdir / "work.elf"
    q = link.run(drv + ["-no-pie", "-o", rel(image)] + [rel(o) for o in linked])
    if q.returncode != 0 or not image.exists():
        print("FAIL workcall: the link failed: %s" % q.stderr[-500:])
        return 1
    fields, fnote = link.progress_fields(image, wdir)
    rows = []
    status, outs, err = link.run_image(image, wdir, 20, progress=(fields, rows))
    line, firsts = link.progress_summary(fields, rows)
    got = dict((f[0], (f[1], f[2])) for f in firsts).get(link.WORK_LABEL, (None, 0))
    ok = status == 0 and "work called 3 done 3 counted 3" in outs and copy.get(link.WORK_ENTRY) in \
        link.UNDEF_TYPES and not any(link.work_call_name(unlink.get(n, n), work) for n in copy) and \
        any(link.work_call_name(unlink.get(n, n), work) and t not in link.UNDEF_TYPES
            for n, t in port_copy.items()) and \
        got[1] == 3 and got[0] is not None and 0.15 < got[0] < 1.5
    if not ok:
        print("FAIL workcall: exit %s, %r; the game copy names %s; read %s (%s)" % (
            status, outs.strip()[-200:], sorted(copy), got, line))
        return 1
    print("ok   workcall: the counting entry in front of %s in the game object's copy only: %s; read while "
          "it ran: %s; it assembles with each of %s in place of '@'" % (name, outs.strip(), line,
                                                                        " ".join(link.LINK_NAME_CHARS)))
    return 0


def check_pad(link, out):
    """The scripted gamepad: port/link/pad.c built with the port's C
    command and PAD_SOURCE (a stand-in for the runtime's two gamepad calls),
    run with a script given out of order and with a bad entry: the start
    button at 0.2 s for 0.3 s, the A button at 0.6 s for the default 0.5 s.
    The number of failures (0 or 1)."""
    def rel(p):
        return os.path.relpath(p, ROOT)
    src = out / "pad-host.c"
    src.write_text(PAD_SOURCE)
    image = out / "pad.elf"
    cc = [f for f in (link.folder_c_command("port/link") or
                      ["clang", "--target=i686-linux-gnu"] + link.PORT_C_FLAGS) if f != "-c"]
    q = link.run(cc + ["-pthread", "-o", rel(image), rel(src), "port/link/pad.c"])
    if q.returncode != 0:
        print("FAIL pad: the test program does not build: %s" % q.stderr[-500:])
        return 1
    script = link.pad_script(["a-button@0.6", "start-button@0.2/0.3,nonsense@1"])
    status, outs, err = link.run_image(image, out, 20, env={"HALO2_PORT_LINK_PAD": script})
    states = [(int(p), int(b, 16), int(a), int(s), float(t)) for p, b, a, s, t in
              re.findall(r"^state (\d+) (0x[0-9a-f]+|0) (-?\d+) (-?\d+) ([0-9.]+)$", outs, re.M)]
    want = [(2, 0x10, -1, 0, 0.2), (2, 0, -1, 0, 0.5), (2, 0, 0, 0, 0.6), (2, 0, -1, 0, 1.1)]
    pads = link.PAD_LINE_RE.findall(err)
    ok = status == 0 and len(states) == len(want) and all(
        g[:4] == w[:4] and abs(g[4] - w[4]) < 0.08 for g, w in zip(states, want)) and \
        any(x.startswith("plugged into port 2") for x in pads) and \
        any(x.startswith("entry left out: nonsense") for x in pads) and \
        sum(1 for x in pads if " down at " in x) == 2
    if not ok:
        print("FAIL pad: exit %s, states %s (expected about %s), pad lines %s" % (status, states, want, pads))
        return 1
    print("ok   pad: %s: %s" % (script, "; ".join(x for x in pads if " at " in x)))
    return 0


WATCH_SPECS = ["g_game_time_globals->8:4", "g_hs_threads", "port_test_absent:2", "unit=port_test_place_index",
               "port_test_places_at->4+[unit&0xffff]*12:float2",
               "port_test_places+[port_test_place_index&0xffff]*12:float3",
               "port_test_places+[port_test_none_index&0xffff]*12:float", "port_test_double:double",
               "lost=port_test_absent", "port_test_places+[lost]*4:float"]
# what each kept watch reads (watch_text), and the watches not read with why
WATCH_WANT = ["0x28", None, "0x56780001", "5 6.75", "-4.25 5 6.75", "", "2.25"]
WATCH_BAD = {"port_test_absent:2": "not in the image: port_test_absent",
             "lost=port_test_absent": "not in the image: port_test_absent",
             "port_test_places+[lost]*4:float": "the watch its index names was left out"}
# specs watch_parse refuses (before anything is built), with a word of why
WATCH_REFUSED = [(["port_test_places+[unit"], "missing"), (["port_test_double:9"], "1 to 8"),
                 (["d=port_test_double:double", "port_test_places+[d]*4"], "not a whole number"),
                 (["a=port_test_double", "a=port_test_byte"], "twice"),
                 (["port_test_places+[" * 5 + "port_test_byte" + "]" * 5], "nest")]


def check_sample(link, out, image, unlink):
    """--sample: the test program three calls deep, spinning (its 'deep'
    mode), sampled every 0.2 s for 1.5 s: each sample stops the run and
    finds the main thread in port_test_deep_b, called from port_test_deep_a,
    port_test_calls and main, in that order and with nothing between them;
    the stand-in script runtime gives game time 40 and one thread (script
    5, until tick 100, evaluating function 3, port_test_evaluate, whose
    expression is a call of function 3 in a call of function 3, six deep,
    the last with the value 7: all six at the default --script-depth, cut
    with '...' below the fourth at --script-depth 4, a second sampled run);
    and the samples' files and run.txt lines are written. --watch
    (WATCH_SPECS): a pointer's field, a global's value, an index by an
    earlier watch's label and masked (the salt in the high half) times a
    record's size, the same index read by an expression of its own, the
    game's none as an index (no value), floats and a double, a global the
    image lacks and a watch whose index names it (not read, with why); and
    the specs watch_parse refuses (WATCH_REFUSED)."""
    bodies = link.ScriptBodies([0, 1, 2, 5])
    sampler = link.Sampler(image, 0.2, unlink, {}, watch=WATCH_SPECS, bodies=bodies)
    status, outs, err = link.run_image(image, out, 1.5, ["deep"], sampler=sampler)
    code = sampler.code
    want = ["port_test_deep_a", "port_test_calls", "main"]
    bad = []
    for seconds, rows, scripts, picture in sampler.samples:
        main_r = [r for r in rows if r[1]]
        if not main_r:
            bad.append("%.1f s: no main thread" % seconds)
            continue
        tid, is_main, nr, sp, pc, chain = main_r[0]
        at = code.function(pc) if pc is not None else None
        names = [code.function(a - 1) for a, how in chain]
        got = [n[1] for n in names if n]
        if nr != -1 or not at or "port_test_deep_b" not in at[1] or len(got) < 3 or \
                any(w not in g for w, g in zip(want, got)) or any(how == "indirect" for a, how in chain[:3]):
            bad.append("%.1f s: %s at %s, calls %s" % (seconds, nr, at[1] if at else pc,
                                                         [(g, h) for g, (a, h) in zip(got, chain)]))
        gt, threads = scripts if scripts else (None, [])
        if gt != 40 or len(threads) != 1 or threads[0][0] != (0x1234 << 16 | 1) or threads[0][2:4] != (5, 100) or \
                len(threads[0][5]) != 1 or threads[0][5][0][:2] != ("function", 3) or \
                not code.function(threads[0][5][0][2] or 0) or \
                "port_test_evaluate" not in code.function(threads[0][5][0][2])[1] or \
                len(threads[0][5][0]) < 4 or threads[0][5][0][3] != expression_levels(
                    threads[0][5][0][2], link.HS_TREE_DEPTH):
            bad.append("%.1f s: script threads %s at game time %s" % (seconds, threads, gt))
    sdir = out / "sample"
    sdir.mkdir(exist_ok=True)
    note, lines = link.write_samples(sdir, sampler, lambda a: "0x%08x" % a, lambda fn: "port_test" in fn[1])
    # --watch: each kept watch's value in every sample, as watch.tsv writes it
    texts = [[link.watch_text(v, w[3]) for v, w in zip(vals, sampler.watches)] for t, vals in sampler.watched]
    why = dict((b, sampler.watch_why.get(b)) for b in sampler.watch_bad)
    if why != WATCH_BAD or [w[0] for w in sampler.watches] != [w for w in WATCH_SPECS if w not in WATCH_BAD] or \
            not texts or any(len(t) != len(WATCH_WANT) or t[1] in ("", "0x0") or
                             any(w is not None and g != w for g, w in zip(t, WATCH_WANT)) for t in texts) or \
            "g_game_time_globals->8:4 changed 0 times" not in note or "the watch its index names was left out" not in note or \
            not (sdir / "watch.tsv").exists() or \
            "\t-4.25 5 6.75\t" not in (sdir / "watch.tsv").read_text():
        bad.append("watched %s, not read %s" % (texts[:1], why))
    refused = []
    for specs, word in WATCH_REFUSED:
        labels, why_not = {}, None
        for i, spec in enumerate(specs):
            try:
                label, expr, kind = link.watch_parse(spec, labels)
                if label:
                    labels[label] = (i, kind)
            except link.WatchError as e:
                why_not = str(e)
        if why_not is None or word not in why_not:
            refused.append("%s: %s" % (specs[-1], why_not or "taken"))
    if refused:
        bad.append("watch_parse took or refused wrongly: %s" % "; ".join(refused))
    text = (sdir / "scripts.tsv").read_text()
    full = "port_test_evaluate (function 3)[" * 6 + "0x7" + "]" * 6
    if len(sampler.samples) < 3 or bad or "port_test_deep_b" not in note or \
            "until tick 100 (+60)" not in text or full not in text:
        print("FAIL sample: %d samples (exit %s); %s; %s" % (len(sampler.samples), status, bad[:2], note[:300]))
        return 1
    # --script-body 0,1,2,5: each body once (they never change), whole;
    # script 5 is past the scenario's three
    btext = (sdir / "script-bodies.txt").read_text() if (sdir / "script-bodies.txt").exists() else ""
    chain = "\n".join("  " * (1 + i) + "port_test_evaluate (function 3)" for i in range(6)) + \
        "\n" + "  " * 7 + "unparsed 0x7\n"
    if [r[3] for r in bodies.rows] != [0, 1, 2] or bodies.reads != len(sampler.samples) or \
            any(not re.search(w, btext) for w in BODY_WANT) or chain not in btext or \
            "script bodies" not in [r[1] for r in lines]:
        print("FAIL sample: --script-body read %s in %d of %d samples; script-bodies.txt: %r" % (
            [r[3] for r in bodies.rows], bodies.reads, len(sampler.samples), btext[-700:]))
        return 1
    # --script-depth 4: the same thread's expression cut below the fourth level
    depth = link.HS_TREE_DEPTH
    link.set_script_depth(4)
    try:
        shallow = link.Sampler(image, 0.2, unlink, {})
        link.run_image(image, out, 0.7, ["deep"], sampler=shallow)
    finally:
        link.set_script_depth(depth)
    cut = [sc[1][0][5][0][3] for s_, rows, sc, pic in shallow.samples
           if sc and sc[1] and len(sc[1][0][5]) == 1 and len(sc[1][0][5][0]) > 3]
    if not cut or any(c != expression_levels(c[2], 4) for c in cut):
        print("FAIL sample: at --script-depth 4 the expression read %s" % (cut[:1],))
        return 1
    tid, is_main, nr, sp, pc, chain = [r for r in sampler.samples[0][1] if r[1]][0]
    print("ok   sample: %d samples, each with the run stopped: in %s, called from %s; the script thread: script "
          "5 until tick 100 at game time 40, evaluating %s, its expression read through six calls to the value 7 "
          "(cut below the fourth at --script-depth 4); watched: the game time 40 through its pointer, a record's "
          "floats by an index another watch holds (%s) and by an index of its own, the game's none as an index "
          "(no value), a double; %d watches not read, with why; %d specs refused" % (
              len(sampler.samples), code.function(pc)[1], " <- ".join(
                  code.function(a - 1)[1] + " (%s)" % how for a, how in chain[:3]),
              code.function(sampler.samples[0][2][1][0][5][0][2])[1], texts[0][3], len(WATCH_BAD),
              len(WATCH_REFUSED)))
    print("ok   sample: --script-body 0,1,2,5: scripts 0, 1 and 2 read whole once in %d samples (script 0 six "
          "calls deep, script 1 a real, a boolean, a short, a global and a script call, script 2 no root), "
          "script 5 never (the scenario has 3)" % bodies.reads)
    return 0


# script-bodies.txt's lines for the test program's scenario (patterns)
BODY_WANT = [r"== script 0 of 3, read at [0-9.]+ s \(game time 40\): type 0, returns void, root node 0x00720002, "
             r"7 nodes\n",
             r"== script 1 of 3 named \"port_test_one\", read at [0-9.]+ s \(game time 40\): type 1, returns void, "
             r"root node 0x007e000e, "
             r"6 nodes\n  port_test_evaluate \(function 3\)\n    real 0\.5\n    boolean true\n    short_integer -2\n"
             r"    global 0x8003\n    script 0\n",
             r"== script 2 of 3, read at [0-9.]+ s \(game time 40\): type 2, returns void, root node 0xffffffff, "
             r"0 nodes\n  \.\.\.\n",
             r"\nNever read: script 5 \(the scenario had 3 scripts\)\n$"]


class BodyMemory:
    """A made-up process memory for check_script_bodies: little-endian
    words and bytes at addresses, read as read_scripts' read_mem reads
    (None where nothing was put), with a count of the reads."""

    def __init__(self):
        self.bytes, self.reads = {}, 0

    def put(self, addr, data):
        for i, b in enumerate(data):
            self.bytes[addr + i] = b

    def word(self, addr, value):
        self.put(addr, struct.pack("<I", value & 0xffffffff))

    def read(self, addr, n):
        self.reads += 1
        got = [self.bytes.get(addr + i) for i in range(n)]
        return bytes(got) if None not in got else None


def check_runtime_overflow(link):
    """The port runtime's stack overflow line with no run: runtime_overflows reads the line of a
    thread whose stack the runtime kept (its ends, the address's distance
    below the bottom, its callers) and of one whose it did not; and
    fault_description takes the line that names the report's own
    instruction and address: a fault below the stack pointer (a large
    frame's probe, which the handler's own rule does not take) is named a
    stack overflow with the runtime's stack ends, one at the stack
    pointer's page keeps the handler's words and adds them, and a line for
    another address changes nothing. The number of failures (0 or 1)."""
    class Names:
        image = None

        def data_where(self, a):
            return "0x%x" % a

    def report(ip, addr, esp, err=6):
        regs = dict(eax=1, ecx=2, edx=3, ebx=4, esp=esp, ebp=esp + 0x40, esi=5, edi=6)
        return "port link: signal 0x0000000b at 0x%08x, address 0x%08x, error 0x%08x, trap 0x0000000e\n" \
               "port link: registers %s\n" % (ip, addr, err, " ".join(
                   "%s 0x%08x" % (r, regs[r]) for r, _ in link.FAULT_REGISTERS))
    kept = "port runtime: stack overflow on thread 4242 (the main thread): at 0x08051234, address 0xff9fd000, " \
           "stack pointer 0xffa00100; the thread's stack 0xff9fe000 to 0xffa3e000 (256 KB), the address 4096 bytes " \
           "below its bottom; callers 0x08050010 0x08050020\n"
    other = "port runtime: stack overflow on thread 77 (not the main thread): at 0x08052000, address 0xe0001000, " \
            "stack pointer 0xe0001010; the thread's stack not kept (no port_host_fault_stack on it); callers " \
            "(none found)\n"
    rows = link.runtime_overflows("x\n" + kept + other)
    want = [{"thread": 4242, "main": True, "ip": 0x08051234, "address": 0xff9fd000, "esp": 0xffa00100,
             "low": 0xff9fe000, "high": 0xffa3e000, "kb": 256, "below": 4096, "callers": [0x08050010, 0x08050020]},
            {"thread": 77, "main": False, "ip": 0x08052000, "address": 0xe0001000, "esp": 0xe0001010, "low": None,
             "high": None, "kb": None, "below": None, "callers": []}]
    notes = {}
    for case, errs in (("probe", kept + report(0x08051234, 0xff9fd000, 0xffa00100)),
                       ("probe alone", report(0x08051234, 0xff9fd000, 0xffa00100)),
                       ("page", kept.replace("0xffa00100", "0xff9fd004") + report(0x08051234, 0xff9fd000, 0xff9fd004)),
                       ("another", other + report(0x08051234, 0xff9fd000, 0xffa00100))):
        f = link.FAULT_RE.search(errs)
        notes[case] = link.fault_description(Names(), errs, f)[2] if f else ""
    words = link.runtime_overflow_words(rows[0]) if rows else ""
    ends = "the port runtime's line: stack overflow on the main thread; the thread's stack 0xff9fe000 to " \
           "0xffa3e000 (256 KB), the address 4096 bytes below its bottom"
    if rows != want or not notes["probe"].startswith("a stack overflow: a write to address 0xff9fd000, 12544 bytes "
                                                     "below the stack pointer 0xffa00100 (a large frame's probe") or \
            ends not in notes["probe"] or "overflow" in notes["probe alone"] or \
            "the stack's words begin at the page past it, 0xff9fe000; " + ends not in notes["page"] or \
            notes["another"] != notes["probe alone"] or "12544 bytes below the stack pointer" not in words:
        print("FAIL runline: rows %s; notes %s; words %r" % (rows, notes, words))
        return 1
    print("ok   runline: the port runtime's stack overflow line read (a kept stack's ends and callers, a thread "
          "with none); a fault 12544 bytes below the stack pointer named a stack overflow by it, one in the "
          "stack pointer's page given its stack's ends too, a line of another address taken for nothing: %s" %
          notes["probe"])
    return 0


def check_stack_limit(link, out):
    """--stack-limit with no game run: the run's soft stack
    limit is the one asked for, set in the started process alone (a shell
    run by run_image says it; link.py's own is unchanged, and a run without
    the option gets link.py's), and the option is refused before anything
    is built without --run or under the least. The number of failures (0
    or 1)."""
    import resource
    if not hasattr(link, "STACK_LIMIT_LEAST"):
        print("ok   stacklimit: skipped (port/link.py has no --stack-limit)")
        return 0
    sdir = out / "stacklimit"
    sdir.mkdir(parents=True, exist_ok=True)
    before = resource.getrlimit(resource.RLIMIT_STACK)
    shell = shutil.which("sh") or "/bin/sh"
    limited = link.run_image(shell, sdir, 20, extra=["-c", "ulimit -s"], stack_limit=200 * 1024)
    plain = link.run_image(shell, sdir, 20, extra=["-c", "ulimit -s"])
    own = "unlimited" if before[0] == resource.RLIM_INFINITY else str(before[0] // 1024)
    script = str(ROOT / "port" / "link.py")
    said = []
    for opts, want in ((["--stack-limit", "100"], "--stack-limit goes with --run"),
                       (["--run", "1", "--stack-limit", str(link.STACK_LIMIT_LEAST - 1)], "the least is %d KB" %
                        link.STACK_LIMIT_LEAST)):
        p = subprocess.run([sys.executable, script, "--check-tools"] + opts, capture_output=True, text=True,
                           cwd=str(ROOT), timeout=120)
        said.append((p.returncode, want in p.stderr, p.stderr.strip()[-200:]))
    if limited[:2] != (0, "200\n") or plain[:2] != (0, own + "\n") or \
            resource.getrlimit(resource.RLIMIT_STACK) != before or any(r != 1 or not ok for r, ok, _ in said):
        print("FAIL stacklimit: limited %r, plain %r (link.py's own %s), refusals %s" % (
            limited[:2], plain[:2], own, said))
        return 1
    print("ok   stacklimit: --stack-limit 200 gives the run 200 KB (link.py's own %s, kept, and a run without it "
          "gets that); without --run and under %d KB it is refused before anything is built" % (
              own, link.STACK_LIMIT_LEAST))
    return 0


def check_script_bodies(link):
    """--script-body with no run: every
    script (all) and some by index, read from a made-up memory laid out as
    include/hs_scheduler.h says: the scenario's count and block, each
    record's type, return type and root, the nodes' pool; a body that
    reads the same again is neither walked again nor written again, one
    that changes (a new constant) is written again, every one is written
    again when the script block's bytes differ (another map with the same
    bodies), and an index past the
    count is never read; script_body_list's refusals; a sample before the
    scenario is set up reads nothing. The number of failures (0 or 1)."""
    mem = BodyMemory()
    addrs = {"g_hs_threads": 0x1000, "g_hs_expression_nodes": 0x1004, "g_game_time_globals": 0x1008, "g_hs_functions_table": 0x1100,
             link.SCENARIO_GLOBAL: 0x1010}
    mem.word(0x1010, 0)
    for name in ("g_hs_threads", "g_hs_expression_nodes", "g_game_time_globals", "g_hs_functions_table"):
        mem.word(addrs[name], 0)
    early = link.ScriptBodies(None)
    early.take(mem.read, addrs, 0.5, None)
    # the nodes: script 0 a call of function 9 (name node 1) with a real
    # 2.5 and a long -70000; script 1 a call of script 0 (name node 5)
    nodes = [(9, 0, -1, 1), (9, 1, 2, 0), (6, 1, 3, 0x40200000), (8, 1, -1, -70000), (0, 2, -1, 5), (0, 1, -1, 0)]
    mem.word(0x1004, 0x3000)
    mem.word(0x3000 + link.POOL_SIZE, link.HS_NODE_SIZE)
    mem.word(0x3000 + link.POOL_HIGH_WATER, len(nodes))
    mem.word(0x3000 + link.POOL_DATA, 0x4000)
    for i, (fi, flags, nxt, value) in enumerate(nodes):
        mem.put(0x4000 + i * link.HS_NODE_SIZE, struct.pack("<hhhBBiii", i, fi, 0, flags, 0, nxt, 0, value))
    # the function table is the global itself (as read_scripts reads it);
    # function 9's entry gives its evaluator at +4
    mem.word(0x1100 + 4 * 9, 0x6000)
    mem.word(0x6004, 0x7700)
    mem.word(0x1010, 0x2000)
    mem.word(0x2000 + link.HS_SCENARIO_SCRIPT_COUNT, 2)
    mem.word(0x2000 + link.HS_SCENARIO_SCRIPTS, 0x2400)
    for i, (stype, rtype, root) in enumerate([(1, 6, 0x00010000), (3, 4, 0x00020004)]):
        mem.put(0x2400 + i * link.HS_SCRIPT_SIZE, bytes(link.HS_SCRIPT_TYPE) + struct.pack("<hhi", stype, rtype, root))
    # script 0's name (s_hs_script::name), with a byte outside printable
    # ASCII; script 1's is empty
    mem.put(0x2400, b"port_test\x01zero\0")
    every, some = link.ScriptBodies(None), link.ScriptBodies([1, 7])
    every.take(mem.read, addrs, 1.0, 30)
    some.take(mem.read, addrs, 1.0, 30)
    walked = every.cache.get("got")
    every.take(mem.read, addrs, 2.0, 60)
    again = every.cache.get("got") is walked
    mem.put(0x4000 + 2 * link.HS_NODE_SIZE + link.HS_NODE_VALUE, struct.pack("<I", 0x3f800000))
    every.take(mem.read, addrs, 3.0, 90)
    some.take(mem.read, addrs, 3.0, 90)
    # another map whose scripts read as these do: the script block's own
    # bytes differ (a record's first byte), so every body is written again
    mem.put(0x2400 + link.HS_SCRIPT_SIZE, b"m")
    every.take(mem.read, addrs, 4.0, 5)
    some.take(mem.read, addrs, 4.0, 5)

    class Code:
        def function(self, addr):
            return (addr, "void __cdecl port_test_nine(void)", None) if addr == 0x7700 else None
    out = ROOT / "build" / "port" / "link-test" / "bodies"
    out.mkdir(parents=True, exist_ok=True)
    note = link.write_script_bodies(out, every, Code(), addrs)
    text = (out / "script-bodies.txt").read_text()
    snote = link.write_script_bodies(out, some, Code(), addrs)
    stext = (out / "script-bodies.txt").read_text()
    enote = link.write_script_bodies(out, early, Code(), addrs)
    first = "== script 0 of 2 named \"port_test\\x01zero\", read at 1.00 s (game time 30): type 1, returns real, " \
            "root node 0x00010000, 3 nodes\n  port_test_nine (function 9)\n    real 2.5\n    long_integer -70000\n"
    changed = "== script 0 of 2 named \"port_test\\x01zero\", read at 3.00 s (game time 90): type 1, returns real, " \
              "root node 0x00010000, 3 nodes\n  port_test_nine (function 9)\n    real 1\n    long_integer -70000\n"
    # another map's script 1 is named by the byte that differs
    renamed = "== script 1 of 2 named \"m\", read at 4.00 s (game time 5): type 3, returns void, root node " \
              "0x00020004, 1 nodes\n  script 0\n"
    call = "== script 1 of 2, read at 1.00 s (game time 30): type 3, returns void, root node 0x00020004, 1 nodes\n" \
           "  script 0\n"
    refused = [link.script_body_list(t)[1] for t in (["x"], ["3,-1"], ["0x8000"])]
    if [(r[0], r[3]) for r in every.rows] != [(1.0, 0), (1.0, 1), (3.0, 0), (4.0, 0), (4.0, 1)] or not again or \
            first not in text or changed not in text or call not in text or "Never read" in text or \
            renamed not in text or renamed not in stext or \
            [(r[0], r[3]) for r in some.rows] != [(1.0, 1), (4.0, 1)] or call not in stext or \
            "Never read: script 7 (the scenario had 2 scripts)" not in stext or \
            "5 bodies written, of 2 scripts, read at 4 samples" not in note or "never read: 7" not in snote or \
            early.rows or early.reads or "no sample found the scenario" not in enote or \
            link.script_body_list(["all", "4"]) != (None, None) or \
            link.script_body_list(["4,2", "4"]) != ([2, 4], None) or None in refused:
        print("FAIL bodies: rows %s, %s; walked again %s; refused %s; %s; %s; %r" % (
            every.rows and [(r[0], r[3]) for r in every.rows], [(r[0], r[3]) for r in some.rows], not again,
            refused, note, snote, text[-600:]))
        return 1
    print("ok   bodies: every script and some by index from a made-up memory: a body read the same is not walked "
          "or written again, one with a new constant is, and every one is again when the script block reads "
          "otherwise (another map); each under its name (a byte outside printable ASCII escaped, none for an "
          "empty one); a real, a long, a function by its evaluator's name, a "
          "script call; an index past the count is never read; a sample before the scenario reads nothing; %d "
          "values refused" % len(refused))
    return 0


def expression_levels(function, depth):
    """read_scripts' expression for the test program's script thread at
    --script-depth depth: six calls of function 3, the last with the value
    7, the calls below depth cut to '...'."""
    def at(level, left):
        # level: the call's place in the chain (0 the outermost); left: the
        # levels of arguments still shown below it
        if left <= 0:
            return ("call", 3, function, [("...",)])
        arg = ("value", 0, 7) if level == 5 else at(level + 1, left - 1)
        return ("call", 3, function, [arg])
    return at(0, depth)


def check_cleanup(link, out):
    """What a run leaves: remove_run_files deletes the drive folders a run
    made and the frame file with its counts file, and keeps a folder that was there before and
    one a HALO2_PORT_DRIVE_<LETTER> folder stands in for; frame_numbers
    reads a made-up 4 x 2 frame. The number of failures (0 or 1)."""
    root = out / "cleanup-root"
    if root.exists():
        link.shutil.rmtree(root)
    (root / "u").mkdir(parents=True)
    (root / "u" / "kept.bin").write_bytes(b"x")
    before = set(os.listdir(root))
    for d in ("z", "n", "q"):
        (root / d).mkdir()
        (root / d / "made.bin").write_bytes(b"y")
    frame = out / "cleanup-frame.bmp"
    # 4 x 2 pixels, rows bottom up: three black, two of one colour, three others
    px = [0, 0, 0, 0x00102030, 0x00102030, 0x00ff0000, 0x0000ff00, 0xff0000ff]
    frame.write_bytes(b"BM" + link.struct.pack("<IHHI", 54 + 32, 0, 0, 54) +
                      link.struct.pack("<IiiHHIIiiII", 40, 4, 2, 1, 32, 0, 32, 0, 0, 0, 0) +
                      link.struct.pack("<8I", *px))
    numbers = link.frame_numbers(frame)
    counts = link.companion_file(frame)
    counts.write_text("frame\t1\n")
    saved = os.environ.get("HALO2_PORT_DRIVE_Q")
    os.environ["HALO2_PORT_DRIVE_Q"] = str(out)
    try:
        note = link.remove_run_files(root, before, [frame, counts])
    finally:
        if saved is None:
            del os.environ["HALO2_PORT_DRIVE_Q"]
        else:
            os.environ["HALO2_PORT_DRIVE_Q"] = saved
    left = sorted(os.listdir(root))
    if numbers != (4, 2, 5, 5) or left != ["q", "u"] or frame.exists() or counts.exists() or \
            not (root / "u" / "kept.bin").exists() or "z:" not in note or "frame file" not in note:
        print("FAIL cleanup: frame numbers %s (expected (4, 2, 5, 5)), left %s (expected ['q', 'u']), "
              "note %r" % (numbers, left, note))
        return 1
    link.shutil.rmtree(root)
    print("ok   cleanup: %s; a made-up frame: %d x %d, %d pixels not black, %d colours" % ((note,) + numbers))
    return 0


EARLY_SOURCE = """/* link_test early: writes a line, waits for the limit's signal, ends with status 5 */
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
static volatile sig_atomic_t told;
static void on_signal(int s) { told = s; }
int main(int argc, char **argv)
{
    signal(SIGTERM, on_signal);
    fprintf(stderr, "port link: game data: a made-up line\\n");
    fprintf(stderr, "root %s\\n", getenv("HALO2_PORT_ROOT"));
    if (access("../quick", F_OK) == 0)
        return 7;
    while (!told)
        usleep(10000);
    fprintf(stderr, "told %d\\n", (int)told);
    return 5;
}
"""


def check_early(link, out):
    """A start with nothing changed: start_key is the same for the same
    files, options and command and another one after any of them changed
    (a source, a header, a script, a list; a new file, one gone), and None
    for options that look into the run; early_start starts the image the
    record names, and nothing when the key, the image or the record is
    another; run_image with it reads all the program wrote before, counts
    the time limit from its start, takes a Ctrl+C that came before it, and
    gives the program's own end when that came first; and a program link.py
    leaves behind is ended. The number of failures (0 or 1)."""
    import argparse as _argparse
    import contextlib
    import io
    fails = []
    base = out / "early"
    shutil.rmtree(base, ignore_errors=True)
    tree, tag = base / "tree", base / "tag"
    names = ("src/a.cpp", "include/a.h", "port/link.py", "port/link/a.c", "port/link/known.tsv", "port/compat/new",
             "port/link/README.md", "port/play/a.txt")
    for name in names:
        (tree / name).parent.mkdir(parents=True, exist_ok=True)
        (tree / name).write_text(name)
    defaults = dict(tag="link", jobs=8, compiler="gcc", game_opt=None, reuse=False, run=None, port_root=None, sample=None,
                    pad_script=None, relink=False)
    asked = dict(defaults, tag="t", compiler="clang", reuse=True, run=30.0)
    key = lambda **more: link.start_key(dict(asked, **more), defaults, ["cc", "-O1"], tree)
    first = key()
    if not first or key(jobs=0, run=5.0, port_root="x", tag="u", relink=True, inner=[]) != first:
        fails.append("the key is not the same for the same program")
    if None not in (key(sample=2.0), key(pad_script="x"), key(reuse=False), key(run=None)) or \
            any(k is not None for k in (key(sample=2.0), key(pad_script="x"), key(reuse=False), key(run=None))):
        fails.append("a key for a start that is no player's")
    if first in (key(game_opt="2"), key(compiler="gcc"), link.start_key(asked, defaults, ["cc", "-O2"], tree)):
        fails.append("the same key for another option or command")
    # a file changed with its size and its time as before (a copy put back): the system's own note of the change tells
    for name in names:
        f = tree / name
        s, now = f.stat(), key()
        f.write_text(name.swapcase())
        os.utime(f, ns=(s.st_atime_ns, s.st_mtime_ns))
        if f.stat().st_size != s.st_size or f.stat().st_mtime_ns != s.st_mtime_ns or \
                (key() != now) != (not name.endswith((".md", ".txt"))):
            fails.append("%s changed: the key is %s" % (name, "another" if key() != now else "the same"))
    first = key()
    had = os.environ.pop("CPATH", None)
    try:
        if key() != first and had is None:
            fails.append("the key changes by itself")
        os.environ["CPATH"] = "port_test"
        if key() == first:
            fails.append("the same key with another CPATH")
    finally:
        os.environ.pop("CPATH", None)
        if had is not None:
            os.environ["CPATH"] = had
    (tree / "src" / "b.cpp").write_text("b")
    more = key()
    (tree / "src" / "b.cpp").unlink()
    if key() != first:
        fails.append("another key once an added file is gone")
    (tree / "include" / "a.h").rename(tree / "a.h")
    less = key()
    if first in (more, less):
        fails.append("the same key with a file more or less")
    # the image, its record and its starts
    tag.mkdir()
    image, src = tag / "image-run.elf", base / "early.c"
    src.write_text(EARLY_SOURCE)
    q = link.run(["clang", "--target=i686-linux-gnu", "-O1", "-o", os.path.relpath(image, ROOT), os.path.relpath(src, ROOT)])
    if q.returncode != 0:
        print("FAIL early: the program does not build: %s" % q.stderr[-400:])
        return 1
    (tag / "image.elf").write_text("")
    args = _argparse.Namespace(port_root=None)
    # the record link.py writes itself, and what it holds
    link._STATES.clear()
    link.write_start_record(tag, "k", image, link_note="", host_note="", run_note="", debug_note="")
    record = json.loads((tag / link.START_RECORD).read_text())
    if record["key"] != "k" or record["image"] != link.file_mark(image) or [p for p, _ in record["outside"]] != link.tool_files() or \
            (tag / (link.START_RECORD + ".part")).exists():
        fails.append("the record written: %s" % str(record)[:300])
    tool = record["outside"][0]

    def start(kept=record, asked_key="k"):
        (tag / link.START_RECORD).write_text(kept if isinstance(kept, str) else json.dumps(kept))
        with contextlib.redirect_stdout(io.StringIO()) as said:
            got = link.early_start(args, tag, asked_key)
        return got, said.getvalue()
    for what, kept, asked_key in (("another key", record, "l"), ("no key", record, None),
                                  ("another image", dict(record, image=[1, 2]), "k"), ("a broken record", "{", "k"),
                                  ("a record of another kind", "[]", "k"),
                                  ("an updated compiler", dict(record, outside=[[tool[0], [tool[1][0]] + [1, 2]]]), "k"),
                                  ("a compiler that is gone", dict(record, outside=[[str(tag / "no-tool"), None]]), "k"),
                                  ("no word on the compilers", dict(record, outside=[]), "k")):
        if start(kept, asked_key)[0] is not None:
            fails.append("started with " + what)
    b = image.read_bytes()
    s = image.stat()
    image.write_bytes(b)                           # another program in its place, its size and time as before
    os.utime(image, ns=(s.st_atime_ns, s.st_mtime_ns))
    if start()[0] is not None:
        fails.append("started another program than the record's")
    record["image"] = link.file_mark(image)
    if link.EARLY:
        fails.append("%d programs left from starts refused" % len(link.EARLY))

    def ended(early, seconds, wait, press=False):
        """(status, its standard error, ended, the seconds it ran)"""
        time.sleep(wait)
        if press:
            os.kill(os.getpid(), signal.SIGINT)
        how, stamps = {}, []
        with contextlib.redirect_stdout(io.StringIO()):
            status, _, errs = link.run_image(image, tag / "run", seconds, stamps=stamps, ended=how, notes=early.notes,
                                             early=early)
        took = time.monotonic() - early.t0
        early.notes.close()
        return status, errs, how, took
    said_all = "port link: game data: a made-up line\nroot %s\ntold 15\n" % (tag / "run" / "root").resolve()
    early, said = start()
    if early is None or "nothing has changed" not in said:
        fails.append("the image did not start (%r)" % said)
    else:
        status, errs, how, took = ended(early, 2.0, 1.2)
        if status is not None or how.get("status") != 5 or errs != said_all or not 1.9 < took < 3.5:
            fails.append("the time limit: status %s, %s, %.1f s, %r" % (status, how, took, errs))
        # a shell's background program ignores Ctrl+C from its start, and so would this one
        before = signal.signal(signal.SIGINT, signal.default_int_handler)
        early, _ = start()
        status, errs, how, took = ended(early, 30.0, 0.5, press=True)
        signal.signal(signal.SIGINT, before if before is not None else signal.SIG_DFL)
        if how.get("status") != 5 or not 0.3 < how.get("interrupted", 0) < 2 or errs != said_all or took > 5:
            fails.append("Ctrl+C before the wait: %s, %.1f s, %r" % (how, took, errs))
        (tag / "quick").write_text("")
        early, _ = start()
        status, errs, how, took = ended(early, 30.0, 0.5)
        (tag / "quick").unlink()
        if status != 7 or how or "root " not in errs:
            fails.append("a program that ended first: status %s, %s, %r" % (status, how, errs))
        early, _ = start()
        time.sleep(0.3)
        early.end()
        early.notes.close()
        if early.proc.poll() != 5:
            fails.append("a program left behind: %s" % early.proc.poll())
    # the clock set back, and ahead, while a program runs: its time limit is the same
    real = time.time
    early, _ = start()
    try:
        time.time = lambda: real() + (-7200 if time.monotonic() - early.t0 < 0.8 else 7200)
        status, errs, how, took = ended(early, 2.0, 0.2)
    finally:
        time.time = real
    if how.get("status") != 5 or not 1.9 < took < 3.5:
        fails.append("the time limit with the clock set back and ahead: %s, %.1f s" % (how, took))
    # one link.py in a tag's folder: another is told, until the first and the game it started have ended
    held = link.hold_tag(tag)
    second = link.hold_tag(tag)
    link._TAG_HELD[:] = [held]
    early, _ = start()
    os.close(held)
    link._TAG_HELD[:] = []
    third = link.hold_tag(tag)
    early.end()
    early.notes.close()
    fourth = link.hold_tag(tag)
    if held is None or held < 0 or second is not None or third is not None or fourth is None:
        fails.append("the tag's folder held: %s, by a second %s, with the game still going %s, after it %s" % (
            held, second, third, fourth))
    os.close(fourth) if fourth is not None and fourth >= 0 else None
    for one in link.EARLY:
        one.end()
    del link.EARLY[:]
    for f in fails:
        print("FAIL early: " + f)
    if not fails:
        print("ok   early: a start with nothing changed: the same key for the same files, options and command, another "
              "after a source, header, script or list changed (its size and time kept too), came or went, none for a run that "
              "is looked into; the image starts from its record and from no other (9 cases, an updated compiler among "
              "them); its lines from before the wait are all read, "
              "the time limit counts from its start and by no clock that is set, a Ctrl+C from before the wait ends it, its "
              "own end is kept, and one left behind is ended; the tag's folder is held for one link.py and its game")
    return 1 if fails else 0


NOPIC_SOURCE = """/* link_test nopic: a function that reads a variable of another file */
extern int port_test_far[4];
int port_test_nopic(int i) { return port_test_far[i & 3]; }
"""


def check_nopic(link, out):
    """with_no_pic: -fno-pic at the end of a port C command, not added to
    one that names a kind of code itself; build_port_sources gives it to a
    file of the runtime's folder, once, and a flag of --port-flag comes
    after it; an object built with it has no place that reads the table of
    addresses, one built with -fPIC has. The number of failures (0 or 1)."""
    import argparse as _argparse
    fails = []
    base = link.folder_c_command("port/link") or ["clang", "--target=i686-linux-gnu"] + link.PORT_C_FLAGS
    for cmd, want in ((base, base + ["-fno-pic"]), (base + ["-fPIC"], base + ["-fPIC"]),
                      (base + ["-fno-pic"], base + ["-fno-pic"]), (base + ["-fno-pie", "-w"], base + ["-fno-pie", "-w"]),
                      (base + ["-fpicture"], base + ["-fpicture", "-fno-pic"])):
        if link.with_no_pic(cmd) != want:
            fails.append("%s made %s" % (cmd, link.with_no_pic(cmd)))
    target, only = "port/runtime/paths.c", link.port_link_files
    link.port_link_files = lambda root=None: [target]
    try:
        ns = _argparse.Namespace(compiler="clang", scratch_sources={}, port_opt=None, port_flag=["-fPIC"], define=[],
                                 online_native=False, target="msvc-elf", no_linux_names=False, no_member_tables=False,
                                 stand_in=[])
        built = (link.build_port_sources(ns, [], out / "nopic") or [{}])[0]
    finally:
        link.port_link_files = only
    kinds = [f for f in built.get("command") or [] if link.PIC_WORD.fullmatch(f)]
    if built.get("status") != "built" or kinds != ["-fno-pic", "-fPIC"]:
        fails.append("%s: %s, the command's kinds of code %s" % (target, built.get("status"), kinds))
    src, tables = out / "nopic.c", []
    src.write_text(NOPIC_SOURCE)
    objdump = link.find_tool("objdump") or "objdump"
    for flag in ("-fno-pic", "-fPIC"):
        obj = out / "nopic.o"
        q = link.run(base + [flag, "-c", "-o", os.path.relpath(obj, ROOT), os.path.relpath(src, ROOT)])
        if q.returncode != 0:
            fails.append("the variable's reader does not compile with %s: %s" % (flag, q.stderr[-300:]))
            continue
        d = subprocess.run([objdump, "-r", str(obj)], capture_output=True, text=True, errors="replace").stdout
        tables.append((flag, "port_test_far" in d, "R_386_GOT" in d))
    if tables != [("-fno-pic", True, False), ("-fPIC", True, True)]:
        fails.append("reads through the table of addresses: %s" % tables)
    for f in fails:
        print("FAIL nopic: " + f)
    if not fails:
        print("ok   nopic: -fno-pic at the end of a port C command that names no kind of code itself (5 command cases), "
              "in the command of %s once, before --port-flag's own; an object built with it reads a variable of "
              "another file at its address, one built with -fPIC through the table" % target)
    return 1 if fails else 0


def check_portopt(link, out):
    """--port-opt: with_port_opt leaves a port C command as it is without a
    level, and with one gives the command with one -O flag (the level
    asked), every other flag in its order; the software pixel stage's file
    (port/graphics/graphics_pixel.c) compiles with its folder's command at
    -O3. The number of failures (0 or 1)."""
    base = link.folder_c_command("port/graphics") or ["clang", "--target=i686-linux-gnu"] + link.PORT_C_FLAGS
    made = link.with_port_opt(base, "3")
    rest = [f for f in base if not re.fullmatch(r"-O[0-3sz]?", f)]
    levels = [f for f in made if re.fullmatch(r"-O[0-3sz]?", f)]
    if link.with_port_opt(base, None) != base or levels != ["-O3"] or made[:-1] != rest:
        print("FAIL portopt: the command at -O3 is %s (from %s)" % (made, base))
        return 1
    obj = out / "portopt-pixel.o"
    q = link.run(made + ["-c", "-o", os.path.relpath(obj, ROOT), "port/graphics/graphics_pixel.c"])
    if q.returncode != 0 or not obj.exists():
        print("FAIL portopt: port/graphics/graphics_pixel.c does not compile at -O3: %s" % q.stderr[-500:])
        return 1
    # --port-flag: a flag at the end of a port C file's own command
    import argparse as _argparse
    target, form = "port/runtime/paths.c", out / "portflag_form.c"
    form.write_text("#ifdef PORT_TEST_FLAG_R353\nint port_test_flag_given = 1;\n#else\nint port_test_flag_not = 1;\n#endif\n")
    flag, said, seen = "-DPORT_TEST_FLAG_R353", {}, {}
    only = link.port_link_files
    link.port_link_files = lambda root=None: [target]
    try:
        for flags in ([], [flag]):
            ns = _argparse.Namespace(compiler="clang", scratch_sources={target: os.path.relpath(form, ROOT)}, port_opt=None,
                                     port_flag=flags, define=[], online_native=False, target="msvc-elf",
                                     no_linux_names=False, no_member_tables=False, stand_in=[])
            seen[len(flags)] = (link.build_port_sources(ns, [], out / ("portflag%d" % len(flags))) or [{}])[0]
            said[len(flags)] = link.port_c_note(ns)
    finally:
        link.port_link_files = only
    plain, given = seen[0].get("command", []), seen[1].get("command", [])
    names = [[n for n, t, size in link.read_symbols(ROOT / seen[k]["object"]) if t in link.STRONG_TYPES]
             if seen[k].get("object") else seen[k].get("error") for k in (0, 1)]
    if names != [["port_test_flag_not"], ["port_test_flag_given"]] or given.count(flag) != 1 or \
            [f for f in given if f != flag] != plain or flag not in said[1] or flag in said[0]:
        print("FAIL portopt: --port-flag=%s: the object has %s with it and %s without; the commands %s and %s; the "
              "summary says %r and %r" % (flag, names[1], names[0], given, plain, said[1], said[0]))
        return 1
    print("ok   portopt: the port's C command at -O3 has one -O flag and keeps the rest in order (%d flags); "
          "the software pixel stage compiles at -O3; --port-flag adds its flag to a port C file's command once, "
          "changes nothing else in it, and is in the summary's words" % len(rest))
    return 0


HOSTFP_SOURCE = """/* link_test hostfp: a double's arithmetic, to read which instructions do it */
double port_test_hostfp(const double *a, int n)
{
    double s = 0;
    int i;
    for (i = 0; i < n; ++i)
        s = s * 0.5 + a[i] * a[i];
    return s;
}
"""


def loaded_bytes(image):
    """What the loader takes from an ELF file: each loaded segment's
    address, flags and bytes, from its program headers."""
    data = image.read_bytes()
    at, size, count = struct.unpack_from("<I", data, 28)[0], *struct.unpack_from("<HH", data, 42)
    rows = []
    for k in range(count):
        kind, off, addr, _, length, whole, flags, _ = struct.unpack_from("<8I", data, at + k * size)
        if kind == 1:
            # the file's own header, whose section table moved, is not the program's
            start = 52 if off == 0 else 0
            rows.append((addr, flags, whole, data[off + start:off + length]))
        elif kind == 0x6474e551:
            rows.append(("stack", flags))
    return rows


SPLIT_SOURCE = """extern int puts(const char *);
int port_test_split_value = 7;
int port_test_split(int a) { return a * port_test_split_value; }
int main(void) { puts("split"); return port_test_split(6); }
"""


def check_split_debug(link, out, asm):
    """The run image's file: split_debug moves the debug
    information of an image linked with the stand-ins to a file beside it.
    The image loads the same bytes, keeps its symbols and its build ID,
    names the file, and runs with the same end; the file holds the debug
    information. An image built without -g stays as it is, and so does one
    objcopy cannot split, or with no objcopy at all. And the program asks
    for no executable stack, which a stand-ins' object without the note would bring.
    The number of failures (0 or 1)."""
    fails = []
    d = out / "split"
    shutil.rmtree(d, ignore_errors=True)
    d.mkdir(parents=True)
    rel = lambda f: os.path.relpath(f, ROOT)
    (d / "split.c").write_text(SPLIT_SOURCE)
    (d / "stand-ins.s").write_text(link.standins_text([]))
    for cmd in (asm + ["-c", "-o", rel(d / "stand-ins.o"), rel(d / "stand-ins.s")],
                asm + ["-g", "-c", "-o", rel(d / "with.o"), rel(d / "split.c")],
                asm + ["-c", "-o", rel(d / "without.o"), rel(d / "split.c")],
                asm + ["-no-pie", "-Wl,--build-id", "-o", rel(d / "with.elf"), rel(d / "stand-ins.o"), rel(d / "with.o")],
                asm + ["-no-pie", "-o", rel(d / "without.elf"), rel(d / "stand-ins.o"), rel(d / "without.o")]):
        p = link.run(cmd)
        if p.returncode != 0:
            print("FAIL splitdebug: %s: %s" % (" ".join(cmd[-3:]), p.stderr[-300:]))
            return 1
    image, aside = d / "with.elf", d / ("with.elf" + link.DEBUG_FILE_SUFFIX)
    symbols = lambda f: link.run(["nm", rel(f)]).stdout
    notes = lambda f: link.run(["readelf", "-nW", rel(f)]).stdout.split("Build ID:")[-1].strip()
    linked, names, build_id, size = loaded_bytes(image), symbols(image), notes(image), image.stat().st_size
    shutil.copy(image, d / "whole.elf")
    note = link.split_debug(image)
    if not aside.exists() or not link.debug_bytes(aside):
        fails.append("no debug information beside the image: %s" % note)
    if link.debug_bytes(image) or image.stat().st_size >= size:
        fails.append("the image still has %d bytes of it, %d bytes in all of %d" % (
            link.debug_bytes(image), image.stat().st_size, size))
    if loaded_bytes(image) != linked:
        fails.append("the image does not load the same bytes")
    if symbols(image) != names or notes(image) != build_id:
        fails.append("the image's symbols or build ID changed")
    if b".gnu_debuglink" not in image.read_bytes() or aside.name.encode() not in image.read_bytes():
        fails.append("the image does not name %s" % aside.name)
    if ("stack", 6) not in linked:
        fails.append("the program's stack: %s, expected read and write alone" % [r for r in linked if r[0] == "stack"])
    r = subprocess.run([str(image)], capture_output=True, timeout=30, stdin=subprocess.DEVNULL)
    if r.returncode != 42 or r.stdout != b"split\n":
        fails.append("the image ended with status %s, output %r" % (r.returncode, r.stdout[:80]))
    # with no objcopy, or one that fails, the image stays as it was linked
    for how, tool in (("not installed", None), ("exit 1", "false")):
        again = d / "again.elf"
        shutil.copy(d / "whole.elf", again)
        whole, find = again.read_bytes(), link.find_tool
        link.find_tool = lambda n: tool if n == "objcopy" else find(n)
        try:
            note = link.split_debug(again)
        finally:
            link.find_tool = find
        if again.read_bytes() != whole or how not in note or len(list(d.glob("again.elf*"))) != 1:
            fails.append("with objcopy %s: %r, files %s" % (how, note, sorted(f.name for f in d.glob("again.elf*"))))
    plain = d / "without.elf"
    whole = plain.read_bytes()
    if link.split_debug(plain) != "no debug information" or plain.read_bytes() != whole or \
            (d / ("without.elf" + link.DEBUG_FILE_SUFFIX)).exists():
        fails.append("an image without debug information was changed")
    if fails:
        print("FAIL splitdebug: " + "; ".join(fails))
        return 1
    print("ok   splitdebug: %d bytes of %d moved beside the image, which loads the same bytes, runs the same and "
          "names the file; its stack is not executable" % (size - image.stat().st_size, size))
    return 0


# a program with idle threads and a busy main thread, both many calls deep
CHAINS_SOURCE = r"""
#include <pthread.h>
#include <unistd.h>
static volatile unsigned count;
__attribute__((noinline)) int port_test_down(int n, int busy)
{
	volatile char room[64];
	room[0] = (char)n;
	if (n > 0)
		return port_test_down(n - 1, busy) + room[0];
	for (;;) {
		if (busy)
			count++;
		else
			pause();
	}
}
static void *waiting(void *p) { return (void *)(long)port_test_down(20, 0); }
int main(void)
{
	pthread_t t;
	int i;
	for (i = 0; i < 6; i++)
		pthread_create(&t, 0, waiting, 0);
	return port_test_down(300, 1);
}
"""


OWN_LIBRARIES_SOURCE = """\
/* generated by port/link/link_test.py: names from the C++ library and from the compiler's support library */
#include <new>
#include <cstdio>
#include <stdexcept>
int main(int argc, char **argv)
{
	unsigned long long big = 1000000007ull * (unsigned)argc;
	char *block = new (std::nothrow) char[16];
	int caught = 0;
	(void)argv;
	try { throw std::runtime_error("own"); } catch (const std::exception &) { caught = 1; }
	delete[] block;
	std::printf("%llu %d\\n", big / (unsigned long long)(argc + 6), caught);
	return 0;
}
"""


def check_own_libraries(link, out, drv):
    """link.py's words for the host's C++ library and the compiler's support
    library (own_library_flags): a program that names something
    in each and is linked with them asks the system for neither and runs;
    without them it asks for both. With no static C++ library on the host
    a program that names nothing in it asks for neither. The number of
    failures (0 or 1)."""
    fails = []
    d = out / "ownlibs"
    shutil.rmtree(d, ignore_errors=True)
    d.mkdir(parents=True)
    rel = lambda f: os.path.relpath(f, ROOT)
    (d / "uses.cpp").write_text(OWN_LIBRARIES_SOURCE)
    (d / "none.cpp").write_text("extern \"C\" int puts(const char *);\nint main(int argc, char **) { "
                                "puts(\"none\"); return (int)(1000000007ull * argc / (argc + 6ull)) & 0; }\n")
    both = ("libstdc++.so.6", "libgcc_s.so.1")
    find = link.host_file

    def build(name, flags):
        image = d / ("%s-%d.elf" % (name, len(list(d.glob("*.elf")))))
        q = link.run(drv + ["-no-pie", "-pthread", "-o", rel(image), rel(d / (name + ".cpp"))] + flags)
        if q.returncode != 0:
            fails.append("%s does not link with %s: %s" % (name, " ".join(flags), q.stderr[-300:]))
            return [], ""
        r = subprocess.run([str(image)], capture_output=True, timeout=30, stdin=subprocess.DEVNULL)
        return link.asked_libraries(image), r.stdout.decode("latin-1") if r.returncode == 0 else "exit %d" % r.returncode
    flags = link.own_library_flags()
    asks, said = build("uses", [])
    if not all(b in asks for b in both):
        fails.append("without the words the program asks for %s" % asks)
    if "-static-libstdc++" in flags and "-static-libgcc" in flags:
        asks, said = build("uses", flags)
        if any(b in asks for b in both) or said != "142857143 1\n":
            fails.append("with %s it asks for %s and says %r" % (" ".join(flags), asks, said))
    link.host_file = lambda n: None if n == "libstdc++.a" else find(n)
    try:
        shared = link.own_library_flags()
    finally:
        link.host_file = find
    asks, said = build("none", shared)
    if "-static-libstdc++" in shared or any(b in asks for b in both) or said != "none\n":
        fails.append("with no static C++ library (%s) a program that names nothing in it asks for %s and says %r" % (
            " ".join(shared), asks, said))
    if fails:
        print("FAIL ownlibs: " + "; ".join(fails))
        return 1
    shutil.rmtree(d, ignore_errors=True)
    print("ok   ownlibs: with %s a program that names something in each asks for neither %s nor %s, and runs; with no "
          "static C++ library on the host, one that names nothing in it asks for neither" % ((" ".join(flags),) + both))
    return 0


def check_sample_chains(link, out, cc):
    """The samples' call chains:
    a program with 6 waiting threads and a busy main thread 300 calls deep
    is sampled every 0.1 s. No chain is worked out while the run stands
    still; the main thread's goes on past the bytes that are searched for
    its start, up to SAMPLE_CHAIN_LINKS, each link the same function; a
    waiting thread's is worked out once and kept while its stack is the
    same; and the chains setting (--sample-chains) leaves out the other
    threads' or every one, each keeping its place. The number of failures
    (0 or 1)."""
    d = out / "chains"
    d.mkdir(parents=True, exist_ok=True)
    (d / "chains.c").write_text(CHAINS_SOURCE)
    image = d / "chains.elf"
    p = link.run(cc + ["-O0", "-fno-omit-frame-pointer", "-no-pie", "-o", os.path.relpath(image, ROOT),
                       os.path.relpath(d / "chains.c", ROOT), "-lpthread"])
    if p.returncode != 0:
        print("FAIL chains: the test program does not build: %s" % p.stderr[-300:])
        return 1
    fails, said = [], []
    for chains in link.SAMPLE_CHAINS:
        sampler = link.Sampler(image, 0.1, None, {}, chains=chains)
        whole, worked, pids = sampler.code.call_chain, [], []
        take = sampler.take

        def noted(pid, seconds, may_stop):
            pids[:] = [pid]
            take(pid, seconds, may_stop)

        def chain(sp, pc, data, read_mem):
            with open("/proc/%d/stat" % pids[0]) as f:
                st = f.read()
            worked.append((st[st.rindex(")") + 2], len(data)))
            return whole(sp, pc, data, read_mem)
        sampler.take, sampler.code.call_chain = noted, chain
        link.run_image(image, d, 1.2, sampler=sampler)
        # the threads are all there from the second sample at the latest
        samples = [rows for seconds, rows, scripts, picture in sampler.samples if len(rows) == 7][1:]
        if len(samples) < 3:
            fails.append("%s: %d samples with 7 threads" % (chains, len(samples)))
            continue
        still = [w for w in worked if w[0] in "Tt"]
        if still:
            fails.append("%s: %d of %d chains worked out while the run stood still" % (chains, len(still), len(worked)))
        if any(n > link.SAMPLE_STACK_BYTES for state, n in worked):
            fails.append("%s: more than SAMPLE_STACK_BYTES searched for a chain's start" % chains)
        if len(sampler.held) != sampler.stops or not sampler.stops:
            fails.append("%s: %d stops, %d timed" % (chains, sampler.stops, len(sampler.held)))
        for rows in samples:
            main_r = [r for r in rows if r[1]][0]
            others = [r for r in rows if not r[1]]
            names = [(sampler.code.function(a - 1) or (0, "?"))[1] for a, how in main_r[5]]
            if any(r[3] is None or r[4] is None for r in rows):
                fails.append("%s: a thread without its place" % chains)
            elif chains == "none" and any(r[5] for r in rows) or chains == "main" and any(r[5] for r in others):
                fails.append("%s: chains of threads left out" % chains)
            elif chains != "none" and (len(names) < link.SAMPLE_CHAIN_LINKS or
                                       set(names[:link.SAMPLE_CHAIN_LINKS]) != {"port_test_down"}):
                fails.append("%s: the main thread's chain has %d links: %s" % (chains, len(names), names[-3:]))
            elif chains == "all" and any(len(r[5]) < 21 for r in others):
                fails.append("all: the waiting threads' chains have %s links" % [len(r[5]) for r in others])
            if fails:
                break
        # a waiting thread's stack stays the same, so most samples work out the
        # main thread's chain alone. Not every one: a thread is now and then
        # caught as it goes back to its wait after the last stop, more often
        # on a loaded machine (27 chains in 11 samples)
        if chains == "all" and len(worked) > 7 * len(sampler.samples) / 2:
            fails.append("all: %d chains worked out in %d samples of 7 threads" % (len(worked), len(sampler.samples)))
        # the rule itself, on a made-up sample: a chain is kept while the
        # thread's place and stack are the same, and only then
        if chains == "all":
            rows = [(n, n == 1, 0, 4096 * n, 64, bytes(16)) for n in (1, 2, 3)]
            asked = []
            sampler.code.call_chain = lambda sp, pc, data, read_mem: asked.append(sp) or [(sp, "test")]
            first, second = sampler.chain_rows(rows, "all"), sampler.chain_rows(rows, "all")
            moved = [rows[0], rows[1][:5] + (b"\1" * 16,), rows[2][:4] + (65, rows[2][5])]
            sampler.chain_rows(moved, "all")
            sampler.chain_rows(moved[:1], "all")
            sampler.chain_rows(moved, "all")
            if asked != [4096, 8192, 12288, 8192, 12288, 8192, 12288] or first != second:
                fails.append("a made-up sample's chains worked out at the stacks %s" % asked)
        (d / chains).mkdir(exist_ok=True)
        note, lines = link.write_samples(d / chains, sampler, lambda a: "0x%08x" % a, lambda fn: True)
        want = {"all": None, "main": "--sample-chains main", "none": "--sample-chains none"}[chains]
        if (want or "--sample-chains") in note and want is None or want is not None and want not in note or \
                "of the stops under" not in note:
            fails.append("%s: the samples' line: %s" % (chains, note[:200]))
        said.append("%s: %d worked out in %d samples" % (chains, len(worked), len(sampler.samples)))
    p = subprocess.run([sys.executable, str(ROOT / "port" / "link.py"), "--check-tools", "--sample-chains", "main"],
                       capture_output=True, text=True, cwd=str(ROOT), timeout=120)
    if p.returncode != 1 or "--sample-chains goes with --sample" not in p.stderr:
        fails.append("--sample-chains without --sample: exit %d, %r" % (p.returncode, p.stderr[-200:]))
    if fails:
        print("FAIL chains: " + "; ".join(fails)[:900])
        return 1
    print("ok   chains: worked out after the run went on again, %d links deep for the main thread, one a waiting "
          "thread while its stack is the same (%s)" % (link.SAMPLE_CHAIN_LINKS, "; ".join(said)))
    return 0


def check_hostfp(link, out):
    """--host-fp: with_host_fp adds HOST_FP_FLAGS at the end of
    a port C command that names neither (the sound folder's), only the
    missing one to a command with -msse2 alone, nothing to a command with
    an -mfpmath of its own (port/graphics') or an -mno-sse flag, and with
    'folder' nothing at all; build_port_sources builds a port C file of the
    runtime's folder with the flags by default (an option set without
    host_fp, as other callers make it) and without them under 'folder';
    and a double's arithmetic built with the sound folder's command
    compiles to SSE2 instructions (mulsd) with the flags and to x87's
    (fmul) without. The number of failures (0 or 1)."""
    import argparse as _argparse
    fails = []
    flags = list(link.HOST_FP_FLAGS)
    if flags != ["-msse2", "-mfpmath=sse"]:
        fails.append("HOST_FP_FLAGS is %s" % flags)
    sound = link.folder_c_command("port/sound") or ["clang", "--target=i686-linux-gnu"] + link.PORT_C_FLAGS
    sound = [f for f in sound if f not in flags and not f.startswith("-mfpmath=")]
    cases = [
        ("the sound folder's command", sound, "sse", sound + flags),
        ("the same, 'folder'", sound, "folder", sound),
        ("a command with -msse2 alone", sound + ["-msse2"], "sse", sound + ["-msse2", "-mfpmath=sse"]),
        ("a command with an -mfpmath of its own", sound + ["-mfpmath=387"], "sse", sound + ["-mfpmath=387"]),
        ("a command that turns SSE off", sound + ["-mno-sse"], "sse", sound + ["-mno-sse"]),
    ]
    graphics = link.folder_c_command("port/graphics")
    if graphics and any(f.startswith("-mfpmath=") for f in graphics):
        cases.append(("port/graphics' command", graphics, "sse", graphics))
    for what, cmd, mode, want in cases:
        got = link.with_host_fp(cmd, mode)
        if got != want:
            fails.append("%s with %s: %s (expected %s)" % (what, mode, got[len(cmd) - 2:], want[len(cmd) - 2:]))
    # build_port_sources: one file of the runtime's folder, by default and with 'folder'
    target = "port/runtime/paths.c"
    seen = {}
    for mode in (None, "folder"):
        ns = _argparse.Namespace(compiler="clang", scratch_sources={}, port_opt=None, define=[],
                                 online_native=False, target="msvc-elf", no_linux_names=False,
                                 no_member_tables=False, stand_in=[])
        if mode:
            ns.host_fp = mode
        only = link.port_link_files
        link.port_link_files = lambda root=None: [target]
        try:
            seen[mode] = (link.build_port_sources(ns, [], out / ("hostfp-" + (mode or "default"))) or [{}])[0]
        finally:
            link.port_link_files = only
    runtime = link.folder_c_command("port/runtime") or []
    own = any(f.startswith(("-mfpmath=", "-mno-sse")) for f in runtime)
    # under 'folder' the runtime file keeps its folder's own command,
    # which may name the flags itself (port/runtime's RUNTIME_CC does)
    for mode, want in ((None, not own), ("folder", all(f in runtime for f in flags))):
        r = seen[mode]
        has = all(f in (r.get("command") or []) for f in flags)
        if r.get("status") != "built":
            fails.append("%s, %s: not built (%s)" % (target, mode or "default", r.get("error")))
        elif has != want and not (mode is None and own):
            fails.append("%s, %s: the command %s the flags" % (target, mode or "default",
                                                              "has" if has else "lacks"))
    # the instructions: SSE2's with the flags, x87's without
    src = out / "hostfp.c"
    src.write_text(HOSTFP_SOURCE)
    objdump = link.find_tool("objdump") or "objdump"
    words = {}
    for mode in ("sse", "folder"):
        obj = out / ("hostfp-%s.o" % mode)
        cmd = link.with_host_fp(sound, mode)
        q = link.run(cmd + ["-c", "-o", os.path.relpath(obj, ROOT), os.path.relpath(src, ROOT)])
        if q.returncode != 0:
            fails.append("the sound folder's command, %s, does not compile: %s" % (mode, q.stderr[-300:]))
            continue
        d = subprocess.run([objdump, "-d", str(obj)], capture_output=True, text=True, errors="replace").stdout
        ops = set(l.split("\t")[2].split()[0] for l in d.splitlines() if l.count("\t") >= 2 and l.split("\t")[2].split())
        words[mode] = ("mulsd" in ops, any(o.startswith("fmul") for o in ops))
    if words and words != {"sse": (True, False), "folder": (False, True)}:
        fails.append("the double's multiply (mulsd, fmul): %s (expected SSE2's with the flags, x87's without)" % words)
    windows_said = windows_hostfp(link, out, src, fails)
    if fails:
        for f in fails:
            print("FAIL hostfp: " + f)
        return 1
    print("ok   hostfp: -msse2 -mfpmath=sse added to a port C command that names neither (%d command cases); "
          "%s built with them by default and without under 'folder'; a double's multiply is mulsd with them "
          "and fmul without; %s" % (len(cases), target, windows_said))
    return 0


# host_windows.h's powf is this cast of pow
HOSTFP_POWER = """/* generated by link_test.py: a power of 2 */
double pow(double x, double y);
float power_of_two(float x) { return 0.99f * (float)pow(2.0f, -2.0f * x); }
"""


def windows_hostfp(link, out, src, fails):
    """--host-fp in the Windows build: windows_port_c_commands
    with this tree's probe and runtime test gives the compiler layer's, the
    runtime's (and the start-up's) and the other port C files' commands
    with HOST_FP_FLAGS added unless the owner's command names an -mfpmath
    of its own, and under 'folder' each as its owner wrote it (the
    runtime's with warnings off); and the double's arithmetic of src built
    with the runtime's command for clang's Windows target is mulsd with the
    flags, and under 'folder' what the owner's command gives (x87's fmul
    when it names no SSE flag).
    The commands of the files that call the C library end with
    WINDOWS_C_LIBRARY_FLAGS, and a power of 2 written in C
    (HOSTFP_POWER) leaves no call of exp2, which msvcrt.dll has not, at
    any level of --port-opt, through each of them. Appends to fails; the
    words for the ok line."""
    import argparse as _argparse
    if not hasattr(link, "windows_port_c_commands"):
        return "the Windows commands not checked (port/link.py has no windows_port_c_commands)"
    probe = link.load_probe()
    rt, lacking = link.windows_owners(probe)
    if rt is None:
        return "the Windows commands not checked (this tree lacks %s)" % ", ".join(lacking)
    flags = list(link.HOST_FP_FLAGS)
    layer_obj = str(out / "hostfp-layer.obj")
    got = {}
    for mode in ("sse", "folder"):
        ns = _argparse.Namespace(compiler="clang", target="msvc", std=None, cc=None, host_headers=False,
                                 host_fp=mode)
        got[mode] = link.windows_port_c_commands(ns, probe, rt, layer_obj)
    owners = {"layer": list(probe.windows_runtime_command(link.probe_namespace(ns, probe), layer_obj)),
              "runtime": [f for f in rt.WINDOWS_CC if not f.startswith("-W")] + ["-w"],
              "port": list(probe.WINDOWS_PORT_CC)}
    for kind, own in owners.items():
        named = any(f.startswith(("-mfpmath=", "-mno-sse")) for f in own)
        library = [] if kind == "layer" else list(getattr(link, "WINDOWS_C_LIBRARY_FLAGS", []))
        want = (own if named else own + [f for f in flags if f not in own]) + library
        if got["sse"].get(kind) != want:
            fails.append("the Windows %s command, default: %s (expected the owner's%s)" % (
                kind, got["sse"].get(kind), "" if named else " with %s at its end" % " ".join(flags)))
        if got["folder"].get(kind) != own + library:
            fails.append("the Windows %s command, 'folder': %s (expected the owner's %s)" % (
                kind, got["folder"].get(kind), own + library))
    said = "the Windows build's 3 port C commands (the compiler layer, the runtime and start-up, the others) " \
        "with the flags by default and as their owners wrote them under 'folder'"
    # the instructions of the runtime's Windows command, both ways
    objdump = link.find_tool("llvm-objdump")
    if not objdump:
        return said + "; their instructions not read (no llvm-objdump)"
    words = {}
    for mode in ("sse", "folder"):
        obj = out / ("hostfp-windows-%s.obj" % mode)
        q = link.run(got[mode]["runtime"] + ["-c", os.path.relpath(src, ROOT), "-o", os.path.relpath(obj, ROOT)])
        if q.returncode != 0:
            if re.search(r"unknown target|No available targets", q.stderr):
                return said + "; their instructions not read (no Windows target in clang)"
            fails.append("the Windows runtime command, %s, does not compile: %s" % (mode, q.stderr[-300:]))
            return said
        d = subprocess.run([objdump, "-d", "--no-show-raw-insn", str(obj)], capture_output=True, text=True,
                           errors="replace").stdout
        ops = set(m.group(1) for m in re.finditer(r"^\s*[0-9a-f]+:\s+([a-z][a-z0-9]*)", d, re.M))
        words[mode] = ("mulsd" in ops, any(o.startswith("fmul") for o in ops))
    # a power of 2: no name that msvcrt.dll lacks
    nm = link.find_tool("llvm-nm")
    power = out / "hostfp-power.c"
    power.write_text(HOSTFP_POWER)
    asked = 0
    for kind in ("runtime", "port") if nm else ():
        for level in ("0", "1", "2", "3"):
            obj = out / ("hostfp-power-%s-%s.obj" % (kind, level))
            q = link.run(link.with_port_opt(got["sse"][kind], level) +
                         ["-c", os.path.relpath(power, ROOT), "-o", os.path.relpath(obj, ROOT)])
            if q.returncode != 0:
                fails.append("a power of 2 with the Windows %s command does not compile: %s" % (kind, q.stderr[-300:]))
                continue
            asked += 1
            listed = subprocess.run([nm, "-u", str(obj)], capture_output=True, text=True, errors="replace").stdout
            names = sorted(set(w for w in listed.split() if w in ("_pow", "_exp2", "_exp2f", "_powf")))
            if names != ["_pow"]:
                fails.append("a power of 2 with the Windows %s command at -O%s asks the C library for %s (expected "
                             "_pow alone: msvcrt.dll has no exp2)" % (kind, level, ", ".join(names) or "nothing"))
    said += "; a power of 2 " + ("stays a call of pow at %d of 8 commands and levels" % asked if nm
                                 else "not read (no llvm-nm)")
    own_sse = any(f in ("-msse2", "-mfpmath=sse") for f in owners["runtime"])
    want = {"sse": (True, False), "folder": (True, False) if own_sse else (False, True)}
    if words != want:
        fails.append("the double's multiply with the Windows runtime command (mulsd, fmul): %s (expected %s)" % (
            words, want))
    return said + "; the double's multiply with the runtime's Windows command is mulsd with them and %s under " \
        "'folder' (its owner's command names %s)" % (
            "mulsd" if own_sse else "fmul", "SSE2" if own_sse else "no SSE flag")


def path_without(out, names):
    """A folder of links to every program on the PATH but the names given
    and their versioned forms (name-18 and so on): a PATH that lacks them.
    The folder's path."""
    folder = out / "tools-path"
    if folder.exists():
        shutil.rmtree(folder)
    folder.mkdir(parents=True)
    for d in os.environ.get("PATH", "").split(os.pathsep):
        if not os.path.isdir(d):
            continue
        for n in sorted(os.listdir(d)):
            if n in names or any(re.fullmatch(re.escape(x) + r"-\d+", n) for x in names):
                continue
            p = os.path.join(d, n)
            if not os.path.lexists(folder / n) and os.path.isfile(p) and os.access(p, os.X_OK):
                os.symlink(p, folder / n)
    return folder


def check_tools(link, probe, out, args):
    """The tools a link needs (link_tools, tool_report): on this host the
    link's options find every needed tool and --check-tools says so with
    status 0; port/link.py run with a PATH that lacks the game files'
    compiler (and, with Microsoft names, one that lacks llvm-undname)
    stops at once, before it makes its folder, with a few plain lines
    naming that tool and its package and no traceback (status 1);
    --check-tools then names it MISSING (status 1). The number of failures
    (0 or 1)."""
    if not hasattr(link, "tool_report"):
        print("FAIL tools: port/link.py has no tool check (tool_report)")
        return 1
    opts = ["--compiler", args.compiler] + (["--target", args.target] if args.compiler == "clang" else [])
    ns = argparse.Namespace(compiler=args.compiler, target=args.target, no_host_link=False, loops=False,
                            game_opt=None, reach=False, trace_files=False, windows=False, windows_run=None,
                            windows_dlls=None, no_types=False)
    lines, missing = link.tool_report(ns, probe)
    if missing:
        print("FAIL tools: this host lacks what the link needs: %s" % "; ".join(m.strip() for m in missing))
        return 1
    script = str(ROOT / "port" / "link.py")
    p = subprocess.run([sys.executable, script, "--check-tools"] + opts, capture_output=True, text=True,
                       cwd=str(ROOT), timeout=120)
    if p.returncode != 0 or "MISSING" in "".join(l for l in p.stdout.splitlines(True) if "(optional)" not in l):
        print("FAIL tools: --check-tools %s: exit %d: %s" % (" ".join(opts), p.returncode, p.stdout[-500:]))
        return 1
    game = "clang++" if args.compiler == "clang" else "g++"
    # the game files' compiler; with Microsoft names also llvm-undname, whose
    # absence would leave the keep units out
    gone = [game] + (["llvm-undname"] if args.compiler == "clang" and "msvc" in args.target else [])
    tag = "link-test-tools"
    tdir = ROOT / "build" / "port" / tag
    said_ok = []
    for tool in gone:
        if tdir.exists():
            shutil.rmtree(tdir)
        env = dict(os.environ, PATH=str(path_without(out, [tool])))
        t0 = time.monotonic()
        q = subprocess.run([sys.executable, script, "--tag", tag, "--files", "src/actors.cpp"] + opts,
                           capture_output=True, text=True, cwd=str(ROOT), env=env, timeout=300)
        took = time.monotonic() - t0
        said = (q.stdout + q.stderr).strip().splitlines()
        c = subprocess.run([sys.executable, script, "--check-tools"] + opts, capture_output=True, text=True,
                           cwd=str(ROOT), env=env, timeout=120)
        shutil.rmtree(out / "tools-path")
        named = [l for l in said if l.strip().startswith(tool + ":")]
        if q.returncode != 1 or "Traceback" in q.stderr or not named or "package" not in named[0] \
                or len(said) > 8 or tdir.exists() or took > 60 \
                or c.returncode != 1 or not re.search(r"^\s*%s\s+MISSING" % re.escape(tool), c.stdout, re.M):
            print("FAIL tools: without %s: exit %d in %.1f s, %d lines, folder made %s: %s; --check-tools exit %d: %s"
                  % (tool, q.returncode, took, len(said), tdir.exists(), "\n".join(said[-10:]), c.returncode,
                     c.stdout[-400:]))
            if tdir.exists():
                shutil.rmtree(tdir)
            return 1
        said_ok.append("without %s it stops in %.1f s with %d lines" % (tool, took, len(said)))
    print("ok   tools: %d tools found for %s (--check-tools exit 0); %s, each naming the tool and its package, "
          "before making its folder, and --check-tools names it missing" % (
              len(lines) - 1, " ".join(opts), "; ".join(said_ok)))
    return 0


def check_windows(link, out):
    """The Windows mode's own parts, without a Windows program run:
    windows_elf_name (a COFF object's name as the ELF objects spell it),
    windows_map and windows_where on a made-up map, windows_owners on a
    tree with no probe, the stand-ins' report read back by
    WINDOWS_MISSING_RE; then, with clang's Windows target and an nm that
    reads COFF, the stand-ins object (each missing function and global
    under its exact name, only the write, the exit and the image base
    undefined) and port/link/start.cpp's main under each object format's
    name. The number of failures (0 or 1)."""
    names = [("_memcpy", "memcpy"), ("_Sleep@4", "_Sleep@4"), ("@port_fast@8", "@port_fast@8"),
             ("?port_test@@YAXXZ", "?port_test@@YAXXZ"), ("__imp__Sleep@4", "_Sleep@4"),
             ("__imp__printf", "printf"), ("__imp_?port_test@@YAXXZ", "?port_test@@YAXXZ")]
    wrong = [(c, link.windows_elf_name(c), e) for c, e in names if link.windows_elf_name(c) != e]
    if wrong:
        print("FAIL windows: COFF names as ELF names: %s" % wrong)
        return 1
    map_file = out / "windows-test.map"
    map_file.write_text(" Address  Publics by Value              Rva+Base       Lib:Object\n\n"
                        " 0001:00000000       _port_first                00401000     first.obj\n"
                        " 0001:00000040       ?port_second@@YAXXZ        00401040     second.obj\n"
                        " 0002:00000000       _port_data                 00402000     first.obj\n")
    rows, owner = link.windows_map(map_file)
    keys = [a for a, n in rows]
    where = link.windows_where(rows, keys, {"?port_second@@YAXXZ": "void port_second(void)"}, 0x401044)
    if len(rows) != 3 or owner.get("_port_data") != "first.obj" or where != "void port_second(void)+0x4" \
            or "outside" not in link.windows_where(rows, keys, {}, 0x400000):
        print("FAIL windows: the map read back: %s, %s, %s" % (rows, owner, where))
        return 1
    rt, lacking = link.windows_owners(None)
    if rt is not None or not lacking:
        print("FAIL windows: a tree with no probe: %s, %s" % (rt, lacking))
        return 1
    # the crash report's callers: the call forms a return
    # address follows, and a made-up image's bytes read by relative address
    callers_said = " (not checked: port/link.py has no follows_call)"
    if hasattr(link, "follows_call"):
        forms = {"0000e811223344": True,           # call rel32
                 "0000000000ffd0": True,           # call eax
                 "0000000000ff10": True,           # call [eax]
                 "000000ff542408": True,           # call [esp+8]
                 "00000000ff55fc": True,           # call [ebp-4]
                 "00ff1500104000": True,           # call [disp32]
                 "ff148500104000": True,           # call [eax*4+disp32]
                 "00ff9600010000": True,           # call [esi+disp32]
                 "00000000000000": False,
                 "8b45088945fc90": False,          # moves and a nop
                 "0000000000ffe0": False,          # jmp eax
                 "0000000000ff30": False,          # push [eax]
                 "00e81122334455": False,          # a call that ends a byte early
                 "0000e8112233": False}            # too few bytes
        wrong = [h for h, want in forms.items() if link.follows_call(bytes.fromhex(h)) != want]
        image = bytearray(0x600)
        image[0:2] = b"MZ"
        struct.pack_into("<I", image, 0x3c, 0x80)
        image[0x80:0x84] = b"PE\0\0"
        struct.pack_into("<H", image, 0x86, 1)                       # one section
        struct.pack_into("<H", image, 0x94, 0xe0)                    # the optional header's size
        image[0x178:0x17d] = b".text"
        struct.pack_into("<IIII", image, 0x180, 0x100, 0x1000, 0x200, 0x400)
        image[0x420:0x425] = bytes.fromhex("e800000000")             # a call; its return address 0x1025
        pe_file = out / "windows-test-image.exe"
        pe_file.write_bytes(bytes(image))
        read = link.pe_reader(pe_file)
        not_pe = link.pe_reader(map_file)
        pe_file.unlink()
        if wrong or read is None or not link.follows_call(read(0x1025 - 7, 7)) or \
                link.follows_call(read(0x1030 - 7, 7)) or read(0x3000, 7) != b"" or not_pe is not None:
            print("FAIL windows: the crash report's callers: call forms read wrong %s; the made-up image %s" % (
                wrong, "not read" if read is None else "return address 0x1025 %s, 0x1030 %s, outside %r, "
                "a map file read as an image: %s" % (link.follows_call(read(0x1025 - 7, 7)),
                                                     link.follows_call(read(0x1030 - 7, 7)), read(0x3000, 7),
                                                     not_pe is not None)))
            return 1
        callers_said = " (%d call forms and %d other byte runs told apart, a made-up image's return address " \
            "read through its section table)" % (sum(forms.values()), len(forms) - sum(forms.values()))
    # the linker's flags: the probe's list when it has one, else link.py's copy
    class probe_with_flags:
        WINDOWS_LINK_FLAGS = ["/NOLOGO", "/PORT_TEST_FLAG"]
    flags_from_probe, said_probe = link.windows_link_flags(probe_with_flags)
    flags_no_probe, said_copy = link.windows_link_flags(None)
    if flags_from_probe != ["/NOLOGO", "/PORT_TEST_FLAG"] or "probe" not in said_probe \
            or flags_no_probe != link.WINDOWS_LINK_FLAGS or "copy" not in said_copy:
        print("FAIL windows: the linker's flags: %s (%s); with no probe %s (%s)" % (
            flags_from_probe, said_probe, flags_no_probe, said_copy))
        return 1
    said = "port link: missing platform: port_test(long) [?port_test@@YGXJ@Z]\n" \
           "port link: called from 0x00401234 (image base 0x00400000)\n"
    m = link.WINDOWS_MISSING_RE.search(said)
    if not m or m.group(1, 2, 3, 4, 5) != ("platform", "port_test(long)", "?port_test@@YGXJ@Z", "00401234",
                                           "00400000"):
        print("FAIL windows: the stand-ins' report is not read back: %s" % (m.groups() if m else None))
        return 1
    # --windows-desktop: the command and the batch file that start the image
    # on a desktop of Wine's own with no display driver, a percent sign in
    # the folder's name doubled for cmd; the status read back; the size
    rdir = out / "windows desktop %run"
    cmd, batch, text = link.windows_desktop_start("wine", rdir / "image-run.exe", rdir, "800x600", "port-test")
    zdir = "Z:" + str(rdir).replace("/", "\\")
    qdir = zdir.replace("%", "%%")
    want_cmd = ["wine", "explorer", "/desktop=port-test,800x600,null", "cmd", "/c", zdir + "\\start.bat"]
    want_text = "@echo off\r\ncd /d \"%s\"\r\n\"%s\\image-run.exe\" > \"%s\\stdout.txt\" 2> \"%s\\stderr.txt\"\r\n" \
                "echo status %%errorlevel%% > \"%s\\status.txt\"\r\n" % ((qdir,) * 5)
    statuses = [(link.windows_desktop_status(t), want) for t, want in
                (("status 5 \r\n", 5), ("status -1073741510 \r\n", 0xC000013A), ("", None), ("status \r\n", None))]
    sizes = [(z, bool(link.WINDOWS_DESKTOP_SIZE_RE.match(z)), want) for z, want in
             (("1920x1080", True), ("800x600", True), ("0x600", False), ("800X600", False), ("800x600x2", False),
              ("800", False))]
    if cmd != want_cmd or batch != rdir / "start.bat" or text != want_text \
            or any(got != want for got, want in statuses) or any(got != want for z, got, want in sizes) \
            or not link.WINDOWS_DESKTOP_SIZE_RE.match(link.WINDOWS_DESKTOP_SIZE):
        print("FAIL windows: the desktop start: %s; %r; %s; %s" % (cmd, text, statuses, sizes))
        return 1
    nm = link.find_tool("llvm-nm")
    functions = [("_port_missing_c", "port_missing_c", "platform"),
                 ("_port_missing_std@8", "port_missing_std", "platform"),
                 ("?port_missing@@YIXJ@Z", "void __fastcall port_missing(long)", "game-no-source")]
    globals_ = [("?port_missing_global@@3JA", 16), ("_port_missing_array", 4096)]
    src, obj = out / "windows-stand-ins.c", out / "windows-stand-ins.obj"
    src.write_text(link.windows_standins_text(functions, globals_))
    q = link.run(["clang", "--target=i686-pc-windows-msvc", "-O1", "-w", "-c", str(src), "-o", str(obj)]) \
        if nm else None
    if q is None or (q.returncode != 0 and re.search(r"unknown target|No available targets", q.stderr)):
        print("ok   windows: COFF names as ELF names (%d), the map read back, a tree with no probe told what it "
              "lacks (%d names), the linker's flags from the probe, the desktop start's command, batch file "
              "and status, the crash report's callers%s; the stand-ins and the start-up for a COFF "
              "target: skipped (no %s)" % (
                  len(names), len(lacking), callers_said, "llvm-nm" if not nm else "Windows target in clang"))
        return 0
    if q.returncode != 0:
        print("FAIL windows: the stand-ins do not compile: %s" % q.stderr[-500:])
        return 1
    defined, undefined = link.coff_symbols(nm, obj)
    want = set(n for n, d, g in functions) | set(n for n, size in globals_)
    allowed = set(["__write", "__imp__ExitProcess@4", "___ImageBase"])
    if not want <= defined or not undefined <= allowed:
        print("FAIL windows: the stand-ins object defines %s of %s and leaves %s undefined (allowed: %s)" % (
            sorted(want & defined), sorted(want), sorted(undefined), sorted(allowed)))
        return 1
    mains = {}
    for key, target in (("ELF", "i686-linux-gnu"), ("COFF", "i686-pc-windows-msvc")):
        sobj = out / ("windows-start-%s.o" % key)
        # the host's C headers stand in for Windows's, as in the probe's msvc targets; of the game's headers it
        # reads one, by a name in quotes
        dirs = [f for d in link.host_include_dirs() if "/lib/gcc/" not in d for f in ("-idirafter", d)]
        q = link.run(["clang++", "--target=" + target, "-fms-extensions", "-w", "-iquote", "include"] +
                     (dirs if key == "COFF" else []) + ["-c", "port/link/start.cpp", "-o", str(sobj)])
        if q.returncode != 0:
            print("FAIL windows: port/link/start.cpp does not compile for %s: %s" % (target, q.stderr[-500:]))
            return 1
        d, _ = link.coff_symbols(nm, sobj)
        mains[key] = sorted(n for n in d if n in ("main", "_main"))
    if mains != {"ELF": ["main"], "COFF": ["_main"]}:
        print("FAIL windows: port/link/start.cpp's main by object format: %s" % mains)
        return 1
    print("ok   windows: COFF names as ELF names (%d), the map read back, a tree with no probe told what it "
          "lacks (%d names), the linker's flags from the probe, the desktop start's command, batch file and "
          "status, the crash report's callers%s; the stand-ins for a COFF target define %d "
          "functions and %d globals under their "
          "names and leave only %s undefined; port/link/start.cpp defines main in an ELF object, _main in a "
          "COFF one" % (len(names), len(lacking), callers_said, len(functions), len(globals_),
                        ", ".join(sorted(undefined))))
    return 0


# check_windows_work: a host process that stands in for the Windows run's
# Wine process: it maps a made-up image file from its first byte (as Wine
# maps the image) with the run's own setting in its environment, and sets
# the word at WINWORK_OFFSET (the counter's place) to 1, 2 and 3, 0.3 s apart
WINWORK_OFFSET = 0x1000
WINWORK_CHILD = r"""
import mmap, struct, sys, time
f = open(sys.argv[1], "rb")
m = mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_COPY)
time.sleep(0.6)
for i in range(3):
    struct.pack_into("<I", m, %d, i + 1)
    time.sleep(0.3)
time.sleep(0.4)
""" % WINWORK_OFFSET
# winsample: the made-up image's places (offsets from its first byte) and
# its map; the stand-in process writes a pointer to a record and one to a
# game time record, then counts a global three times and the game time with it
WINSAMPLE_PLACES = {"value": 0x1000, "pointer": 0x1010, "times": 0x1020, "record": 0x1100, "clock": 0x1200}
WINSAMPLE_CHILD = r"""
import ctypes, os, struct, sys, time
# the image file mapped from its first byte below 4 GB, as a 32-bit
# process has it (its pointers are 4 bytes): private, at the first free
# place of a few tried (mmap's MAP_FIXED_NOREPLACE)
libc = ctypes.CDLL(None, use_errno=True)
libc.mmap.restype = ctypes.c_void_p
libc.mmap.argtypes = [ctypes.c_void_p, ctypes.c_size_t, ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_long]
fd = os.open(sys.argv[1], os.O_RDONLY)
size = os.fstat(fd).st_size
base = None
for hint in range(0x30000000, 0x70000000, 0x01000000):
    got = libc.mmap(hint, size, 3, 0x02 | 0x100000, fd, 0)
    if got == hint:
        base = got
        break
if base is None:
    sys.exit("no place below 4 GB")
m = (ctypes.c_char * size).from_address(base)
struct.pack_into("<I", m, %(record)d + 8, 0xabcd)
struct.pack_into("<I", m, %(pointer)d, base + %(record)d)
struct.pack_into("<I", m, %(times)d, base + %(clock)d)
struct.pack_into("<i", m, %(clock)d + %(offset)d, 40)
time.sleep(0.6)
for i in range(3):
    struct.pack_into("<I", m, %(value)d, i + 1)
    struct.pack_into("<i", m, %(clock)d + %(offset)d, 41 + i)
    time.sleep(0.3)
time.sleep(0.4)
"""


def winsample_map(base, code=None):
    """A made-up lld-link map of the winsample image: a code section with
    two functions (one a C name; or code's [(offset, name, object)]), a
    data section with the globals the stand-in process writes (Microsoft
    names, and one C name) and the script threads' other globals at
    zero."""
    owners = dict((n, o) for a, n, o in code or ())
    rows = ([(1, a, n) for a, n, o in code] if code else
            [(1, 0x10, "?port_test_function@@YAXXZ"), (1, 0x80, "_port_test_c_function")]) + [
            (3, WINSAMPLE_PLACES["value"], "?g_4e0001@@3IA"), (3, WINSAMPLE_PLACES["pointer"], "_port_test_pointer"),
            (3, WINSAMPLE_PLACES["times"], "?g_game_time_globals@@3PAUs_game_time_globals@@A"),
            (3, 0x1030, "?g_hs_threads@@3PAUs_record_pool@@A"), (3, 0x1034, "?g_hs_expression_nodes@@3PAUs_record_pool@@A"),
            (3, 0x1038, "?g_hs_functions_table@@3PAXA")]
    lines = [" image-run", "", " Preferred load address is %016x" % base, "",
             " Start         Length     Name                   Class",
             " 0001:00000000 00000100H .text                   CODE",
             " 0003:00000000 00002000H .data                   DATA", "",
             "  Address         Publics by Value              Rva+Base               Lib:Object", ""]
    for section, offset, name in rows:
        lines.append(" %04x:%08x       %-40s %016x     %s" % (section, offset, name, base + offset,
                                                             owners.get(name, "made-up.obj")))
    return "\n".join(lines) + "\n"


# winsample's threads' places on request: a made-up Windows
# image whose one code section holds the file's first 0x200 bytes, with
# five functions that call one another by displacement, each call's return
# address 8 bytes into its function: main calls a game function, that one
# another, that one a port function (built with optimisation: no frame
# pointer of its own), which calls a second port function, where the main
# thread is; and a sixth that calls main (a stale return address's call)
WINREQUEST_CODE = [(0x40, "_port_test_wait", "port__test.obj"), (0x50, "_port_test_present", "port__test.obj"),
                   (0x60, "?port_test_frame@@YAXXZ", "unknown_test.obj"),
                   (0x70, "?port_test_loop@@YAXXZ", "unknown_test.obj"), (0x80, "_main", "port__link__start.obj"),
                   (0x90, "_port_test_other", "port__test.obj")]
WINREQUEST_CALLS = [(0x50, 0x40), (0x60, 0x50), (0x70, 0x60), (0x80, 0x70), (0x90, 0x80)]


def winrequest_image(size=0x2000):
    """The made-up image's bytes: the two signatures and the section table
    pe_reader reads (the header at 0x100, one section of code from the
    file's first byte), and at each of WINREQUEST_CALLS' functions three
    bytes, then a call by displacement to the function it names."""
    data = bytearray(size)
    data[0:2] = b"MZ"
    struct.pack_into("<I", data, 0x3c, 0x100)
    data[0x100:0x104] = b"PE\0\0"
    struct.pack_into("<HH", data, 0x104, 0x14c, 1)          # the machine, one section
    struct.pack_into("<H", data, 0x114, 0)                  # no optional header
    data[0x118:0x120] = b".text\0\0\0"
    struct.pack_into("<IIII", data, 0x120, 0x200, 0, 0x200, 0)
    struct.pack_into("<I", data, 0x13c, 0x60000020)         # code, executed, read
    for at, target in WINREQUEST_CALLS:
        data[at + 3] = 0xe8
        struct.pack_into("<i", data, at + 4, target - (at + 8))
    return bytes(data)


def winrequest_lines(number, base, sp=0x0032f000):
    """A request's list as the Windows start-up writes it,
    for the made-up image at base: the main thread in
    port_test_wait, whose stack holds, from the stack pointer up: a word,
    the frame pointer the port function saved beside its return address
    into port_test_present, a stale return address (its call goes to
    main), the return address into the game's port_test_frame, that
    function's frame (the next frame's address and the return address into
    port_test_loop), and port_test_loop's (into main); and a thread
    outside the image with one word. The stack pointer's value moves the
    chain's addresses with it."""
    words = [0x11111111, sp + 0x20, base + 0x58, 0, base + 0x98, base + 0x68, 0, 0,
             sp + 0x30, base + 0x78, 0, 0, sp + 0x40, base + 0x88, 0, 0, 0, 0]
    return [
        "port windows: the threads at request %d: 2 (the requests' own thread left out), each held still in turn; "
        "up to 64 stack words each, from the stack pointer up" % number,
        "port windows: thread 0x00000024 (the main thread) at 0x%08x (image base 0x%08x); stack pointer 0x%08x, "
        "top 0x00340000; stack words: %s" % (base + 0x44, base, sp, " ".join("0x%08x" % w for w in words)),
        "port windows: thread 0x00000030 at 0x7bc3a0b1 (image base 0x%08x); stack pointer 0x0062fe00, top "
        "0x00640000; stack words: 0x00000001" % base,
        "port windows: the threads' places end (lines written: 2)"]


class WinRequestAnswers(threading.Thread):
    """A stand-in for the Windows start-up's requests thread: whenever the
    request's file is there, it writes a list (winrequest_lines) to the
    errors file and removes the request's file, as the start-up does; the
    image's place is the stand-in process's (windows_image_process), looked
    for until found. skip: the requests (counted from 1) it leaves
    unanswered, the file left where it is."""

    def __init__(self, link, request_file, errs_file, image_file, marker, skip=()):
        threading.Thread.__init__(self, daemon=True)
        self.link, self.request, self.errs, self.image, self.marker = link, request_file, errs_file, image_file, marker
        self.skip, self.seen, self.written, self.done, self.base = set(skip), 0, 0, threading.Event(), None
        self.left = False

    def run(self):
        while not self.done.wait(0.01):
            if not self.request.exists():
                self.left = False
                continue
            if self.left:
                continue
            if self.base is None:
                found = self.link.windows_image_process(self.image, self.marker)
                if not found:
                    continue
                self.base = found[1]
            self.seen += 1
            if self.seen in self.skip:
                self.left = True
                continue
            self.written += 1
            with open(self.errs, "a") as f:
                f.write("a line of the game's\n" + "\n".join(winrequest_lines(self.written, self.base)) + "\n")
            try:
                self.request.unlink()
            except OSError:
                pass

    def stop(self):
        self.done.set()
        self.join(5)


# winplaces: the Windows start-up's lines at its time limit (the form of
# port/runtime/test.py's WINDOWS_THREAD_LINE), with the image at
# 0x10000000: the main thread in port_test_function with two return
# addresses among its words (one a data address, one Wine's), a thread
# outside the image whose one word follows no call, one that could not be
# opened; and the main thread's own line before them
WINPLACES_BASE = 0x10000000
WINPLACES_LINES = [
    "port windows: still running after 60 s; the program ends itself through exit",
    "port windows: the main thread at 0x10000015 (image base 0x10000000); stack: 0x10000085 0x10000018",
    "port windows: the threads at the time limit: 3 (the time limit's own two left out), each held still in turn; "
    "up to 256 stack words each, from the stack pointer up",
    "port windows: thread 0x00000024 (the main thread) at 0x10000015 (image base 0x10000000); stack pointer "
    "0x0032fe00, top 0x00340000; stack words: 0x00000001 0x10000085 0x10001010 0x7bc30000 0x10000018",
    "port windows: thread 0x00000030 at 0x7bc3a0b1 (image base 0x10000000); stack pointer 0x0062fe00, top "
    "0x00640000; stack words: 0x10000090",
    "port windows: thread 0x00000031 could not be opened (it may have ended)",
    "port windows: the threads' places end (lines written: 3)"]


def check_windows_places(link, out):
    """The threads' places the Windows start-up writes at its time limit,
    read with no Windows program
    run, by the made-up map of the winsample image (code at 0x10 and 0x80)
    and made-up image bytes where only the words at +0x18 and +0x85 follow a
    call: a row a thread (its id, main marked; where it was, rebased from
    0x10000000; the image's return addresses on its stack, the data word
    and the word that follows no call left out; its stack pointer, top and
    words), the summary's words; the same lines written at a crash
    ("the threads at the crash", the note saying so); a count row when
    the line after them is missing; a row for places not done in time; and, from a start-up that
    writes only the main thread's line, its one row. Each made-up line
    matches port/runtime/test.py's WINDOWS_THREAD_LINE when the tree's
    runtime test has it. The number of failures (0 or 1)."""
    if not hasattr(link, "windows_thread_places"):
        print("ok   winplaces: skipped (port/link.py has no windows_thread_places)")
        return 0
    wdir = out / "winplaces"
    shutil.rmtree(wdir, ignore_errors=True)
    wdir.mkdir(parents=True)
    map_file = wdir / "image-run.map"
    map_file.write_text(winsample_map(link.WINDOWS_BASE))
    rows = link.windows_map(map_file)[0]
    keys = [a for a, n in rows]

    def code(rva, n):
        return b"\0\0\xe8\0\0\0\0" if n == 7 and rva + 7 in (0x18, 0x85) else b"\0" * n
    text = "\n".join(WINPLACES_LINES) + "\n"
    dem = {}
    got, note = link.windows_thread_places(text, rows, keys, dem, code)
    main_r = [r for r in got if r[1] == "0x00000024 (main)"]
    other = [r for r in got if r[1] == "0x00000030"]
    gone = [r for r in got if r[1] == "0x00000031"]
    bad = []
    if len(got) != 3 or not main_r or not other or not gone:
        bad.append("rows %s" % (got,))
    else:
        m = main_r[0]
        if not re.match(r"^at .*port_test_function.*\+0x5$", m[2]) or \
                not re.match(r"^.*port_test_c_function.*\+0x4 <- .*port_test_function.*\+0x7$", m[3]) or \
                m[4] != "stack pointer 0x0032fe00, top 0x00340000; 5 stack words, 2 of them the image's return " \
                        "addresses":
            bad.append("the main thread's row %s" % (m,))
        if other[0][2] != "at 0x7bc3a0b1 (outside the image)" or other[0][3] != "" or \
                "1 stack words, 0 of them" not in other[0][4]:
            bad.append("the other thread's row %s" % (other[0],))
        if gone[0][2] != "could not be opened (it may have ended)":
            bad.append("the thread that ended %s" % (gone[0],))
    if "3 threads, up to 256 stack words each; the main thread at " not in note or \
            "port_test_c_function" not in note:
        bad.append("the note %r" % note)
    # the line after them missing, or a count before them that is not the
    # lines': a count row; places not done in time
    short, snote = link.windows_thread_places("\n".join(WINPLACES_LINES[:-1]) + "\n", rows, keys, dem, code)
    if [r for r in short if r[1] == "count"] != [("thread", "count", "3 said before them, 3 lines (3 in their form), "
                                                  "nothing said after them", "", "")]:
        bad.append("with no line after them %s" % ([r for r in short if r[1] == "count"],))
    four = "\n".join([WINPLACES_LINES[2].replace("limit: 3 ", "limit: 4 ")] + WINPLACES_LINES[3:]) + "\n"
    if [r for r in link.windows_thread_places(four, rows, keys, dem, code)[0] if r[1] == "count"] != \
            [("thread", "count", "4 said before them, 3 lines (3 in their form), 3 said after them", "", "")]:
        bad.append("with 4 said before 3 lines: no count row")
    late, lnote = link.windows_thread_places(
        "\n".join(WINPLACES_LINES[:3]) + "\nport windows: the threads' places were not done in 10 s; the process "
        "ends at once\n", rows, keys, dem, code)
    if ("thread", "not read", "the threads' places were not done in 10 s; the process ends at once", "", "") \
            not in late or "not done in 10 s" not in lnote:
        bad.append("places not done %s, %r" % (late, lnote))
    # a start-up that writes the main thread's line only
    alone, anote = link.windows_thread_places("\n".join(WINPLACES_LINES[:2]) + "\n", rows, keys, dem, code)
    if len(alone) != 1 or alone[0][1] != "main" or "port_test_function" not in alone[0][2] or \
            not re.match(r"^.*port_test_c_function.*\+0x4 <- .*port_test_function.*\+0x7$", alone[0][3]) or \
            "no other thread's place" not in anote:
        bad.append("the main thread's line alone %s, %r" % (alone, anote))
    # the same places written at a crash:
    # the same rows, the note says when
    crash, cnote = link.windows_thread_places(text.replace("the threads at the time limit:", "the threads at the crash:"),
                                              rows, keys, dem, code)
    if hasattr(link, "windows_request_lists"):
        # the first line is the thread
        # that crashed, as the exception left it; here the main thread
        first = "the thread that crashed, as the exception left it; "
        if len(crash) != len(got) or crash[1:] != got[1:] or crash[0][:4] != main_r[0][:4] or \
                crash[0][4] != first + main_r[0][4] or \
                not cnote.startswith("the threads' places at the crash (windows/run.txt): 3 threads, up to 256 stack "
                                     "words each; the thread that crashed (the main thread) at ") or \
                "; the main thread at" in cnote:
            bad.append("the places at a crash %s, %r" % (crash, cnote))
        # a crash on another thread: that thread first, then the main thread
        swapped = "\n".join([WINPLACES_LINES[2].replace("the time limit:", "the crash:"), WINPLACES_LINES[4],
                             WINPLACES_LINES[3], WINPLACES_LINES[5], WINPLACES_LINES[6]]) + "\n"
        other_c, onote = link.windows_thread_places(swapped, rows, keys, dem, code)
        if len(other_c) != 3 or other_c[0][1] != "0x00000030" or not other_c[0][4].startswith(first) or \
                other_c[1][1] != "0x00000024 (main)" or other_c[1][4].startswith(first) or \
                "the thread that crashed (0x00000030) at 0x7bc3a0b1 (outside the image); the main thread at " \
                not in onote:
            bad.append("a crash on another thread %s, %r" % (other_c, onote))
        # lists written on request before the time limit's (a sample's):
        # the time limit's rows and note as without them, the lists counted
        asked = "\n".join(WINPLACES_LINES[:1] + winrequest_lines(1, WINPLACES_BASE) + ["a line of the game's"] +
                          winrequest_lines(2, WINPLACES_BASE)[:-1] + WINPLACES_LINES[1:]) + "\n"
        lists, rest = link.windows_request_lists(asked)
        with_lists = link.windows_thread_places(asked, rows, keys, dem, code)
        if with_lists != (got, note) or [(l["number"], l["said"], l["lines"], len(l["places"]), l["ended"])
                                         for l in lists] != [(1, 2, 2, 2, 2), (2, 2, 2, 2, None)] or \
                rest != "\n".join(WINPLACES_LINES[:1] + ["a line of the game's"] + WINPLACES_LINES[1:]) + "\n":
            bad.append("with lists written on request: %s, %r; the lists %s" % (
                with_lists[0], with_lists[1][:120], [(l["number"], l["lines"], l["ended"]) for l in lists]))
    elif crash != got or not cnote.startswith("the threads' places at the crash (windows/run.txt): 3 threads, up to "
                                              "256 stack words each; the main thread at "):
        bad.append("the places at a crash %s, %r" % (crash, cnote))
    unknown, unote = link.windows_thread_places(
        "port windows: the main thread at an unknown place (its registers could not be read)\n", rows, keys, dem, code)
    if unknown != [("thread", "main", "an unknown place (its registers could not be read)", "",
                    "the main thread's line (no other thread's place)")]:
        bad.append("an unknown place %s" % (unknown,))
    nothing = link.windows_thread_places("port windows: still running after 60 s\n", rows, keys, dem, code)
    if nothing != ([], ""):
        bad.append("no places %s" % (nothing,))
    # the start-up's own pattern, when this tree's runtime test has it
    probe = link.load_probe()
    rt = probe.load_runtime_test() if probe is not None and hasattr(probe, "load_runtime_test") else None
    pattern = getattr(rt, "WINDOWS_THREAD_LINE", None)
    if pattern is not None:
        unmatched = [l for l in WINPLACES_LINES if l.startswith("port windows: thread ") and not pattern.match(l)]
        if unmatched:
            bad.append("lines not in the start-up's form: %s" % unmatched)
    if bad:
        print("FAIL winplaces: %s" % "; ".join(bad))
        return 1
    print("ok   winplaces: the threads' places at the time limit, by a made-up map with the image moved: the main "
          "thread with 2 return addresses of 5 words, a thread outside the image, one that ended; the same "
          "written at a crash, the thread that crashed first and named (the main thread, or another before "
          "it); two lists written on request before them left out of the rows; a count row, places not done, "
          "the main thread's line alone and at an unknown place; %s" % (
              "the made-up lines in port/runtime/test.py's own form" if pattern is not None else
              "port/runtime/test.py has no WINDOWS_THREAD_LINE yet, its form not checked"))
    return 0


WINWORK_GAME = r"""
/* generated by port/link/link_test.py: a game file that calls the work call twice */
void __stdcall port_test_work(void);
void __cdecl port_test_game(void)
{
	port_test_work();
	port_test_work();
}
"""
WINWORK_PORT = r"""
/* generated by port/link/link_test.py: the work call's definition, as a port file gives it */
void __stdcall port_test_work(void)
{
}
"""


def check_windows_work(link, out):
    """The Windows run's own parts, with no Windows program run:
    windows_run_env, windows_end_kind, windows_work_call on COFF objects
    (with clang's Windows target, llvm-nm, llvm-objcopy and lld-link),
    windows_progress_fields (with the probe's Windows C command),
    windows_image_process and WindowsProgressReader on a host process, and
    child_subreaper. The number of failures (0 or 1)."""
    if not hasattr(link, "windows_work_call"):
        print("ok   winwork: skipped (port/link.py has no windows_work_call)")
        return 0
    # the settings the Windows program gets as Z: paths
    env = link.windows_run_env({"HALO2_PORT_XBE": "/srv/player/game.xbe", "HALO2_PORT_DRIVE_D": "/data",
                                "HALO2_PORT_GAMEPAD_SCRIPT": "/s/pad.txt", "HALO2_PORT_FRAME_FILE": "rel/f.bmp",
                                "HALO2_PORT_ROOT": "Z:/r", "HALO2_PORT_OTHER": "/x", "HOME": "/srv/player"})
    want = {"HALO2_PORT_XBE": "Z:/srv/player/game.xbe", "HALO2_PORT_DRIVE_D": "Z:/data",
            "HALO2_PORT_GAMEPAD_SCRIPT": "Z:/s/pad.txt", "HALO2_PORT_FRAME_FILE": "rel/f.bmp",
            "HALO2_PORT_ROOT": "Z:/r", "HALO2_PORT_OTHER": "/x", "HOME": "/srv/player"}
    # the window's settings: a key script and a
    # library named by a host path; a library named by its file or "system"
    # stays as it is; the window's state file and key map file,
    # a file named without a folder left alone
    window = [link.windows_run_env({"HALO2_PORT_WINDOW_KEY_SCRIPT": "/s/keys.txt",
                                    "HALO2_PORT_WINDOW_LIBRARY": "/l/SDL2.dll"}),
              link.windows_run_env({"HALO2_PORT_WINDOW_LIBRARY": "SDL2.dll"}),
              link.windows_run_env({"HALO2_PORT_WINDOW_LIBRARY": "system"}),
              link.windows_run_env({"HALO2_PORT_WINDOW_STATE_FILE": "/t/window-state.txt",
                                    "HALO2_PORT_WINDOW_MAP_FILE": "/t/keys.map"}),
              link.windows_run_env({"HALO2_PORT_WINDOW_STATE_FILE": "window-state.txt",
                                    "HALO2_PORT_WINDOW_MAP_FILE": "Z:/t/keys.map"})]
    window_want = [{"HALO2_PORT_WINDOW_KEY_SCRIPT": "Z:/s/keys.txt", "HALO2_PORT_WINDOW_LIBRARY": "Z:/l/SDL2.dll"},
                   {"HALO2_PORT_WINDOW_LIBRARY": "SDL2.dll"}, {"HALO2_PORT_WINDOW_LIBRARY": "system"},
                   {"HALO2_PORT_WINDOW_STATE_FILE": "Z:/t/window-state.txt",
                    "HALO2_PORT_WINDOW_MAP_FILE": "Z:/t/keys.map"},
                   {"HALO2_PORT_WINDOW_STATE_FILE": "window-state.txt", "HALO2_PORT_WINDOW_MAP_FILE": "Z:/t/keys.map"}]
    if env != want or window != window_want:
        print("FAIL winwork: the settings as the Windows program gets them: %s; the window's: %s" % (env, window))
        return 1
    # the "ended" row's kind, in the order the status row's words are chosen
    kinds = [(a, link.windows_end_kind(*a[:6]), a[6]) for a in (
        (True, True, True, True, 5, True, "missing function"), (False, True, True, True, 5, True, "fault"),
        (False, False, True, True, 5, True, "interrupt"), (False, False, False, True, None, True, "no status"),
        (False, False, False, False, link.WINDOWS_TIME_STATUS, False, "time limit"),
        (False, False, False, False, 0, True, "time limit"), (False, False, False, False, 1, False, "exit"))]
    if any(got != w for a, got, w in kinds):
        print("FAIL winwork: the ended row's kinds: %s" % [(got, w) for a, got, w in kinds if got != w])
        return 1
    said = ["3 host-path settings as Z: paths (HALO2_PORT_XBE among them), a relative one and the others left alone; "
            "the window's key script and library as Z: paths, a library named by its file or 'system' left alone, "
            "its state file and key map file as Z: paths",
            "%d ended kinds" % len(kinds)]
    # the counting entry in a COFF link
    nm, objcopy, lld = link.find_tool("llvm-nm"), link.find_tool("llvm-objcopy"), link.find_tool("lld-link")
    wdir = out / "winwork"
    if wdir.exists():
        shutil.rmtree(wdir)
    wdir.mkdir(parents=True)
    game_c, port_c = wdir / "game.c", wdir / "port.c"
    game_c.write_text(WINWORK_GAME)
    port_c.write_text(WINWORK_PORT)
    game_o, port_o = wdir / "game.obj", wdir / "port.obj"
    qs = [link.run(["clang", "--target=i686-pc-windows-msvc", "-c", str(c), "-o", str(o)])
          for c, o in ((game_c, game_o), (port_c, port_o))] if nm and objcopy and lld else []
    if not qs or any(q.returncode != 0 and re.search(r"unknown target|No available targets", q.stderr) for q in qs):
        said.append("the COFF counting entry skipped (no %s)" % (
            "llvm-nm, llvm-objcopy or lld-link" if not qs else "Windows target in clang"))
    else:
        if any(q.returncode for q in qs):
            print("FAIL winwork: the made-up files do not compile: %s" % " ".join(q.stderr[-300:] for q in qs))
            return 1

        def wrun(cmd, **kw):
            return link.run([str(c) for c in cmd], **kw)
        swap, entry, note = link.windows_work_call(wdir / "plan", wrun, nm, [game_o], [port_o], work="port_test_work")
        copy = wdir / "plan" / "work-call" / "game.obj"
        if swap != {game_o: copy} or entry != [wdir / "plan" / "work-call" / "work-call.obj"] or \
                "_port_test_work@0" not in note:
            print("FAIL winwork: the plan: %s, %s, %s" % (swap, entry, note))
            return 1
        copy_def, copy_undef = link.coff_symbols(nm, copy)
        game_def, game_undef = link.coff_symbols(nm, game_o)
        entry_def, entry_undef = link.coff_symbols(nm, entry[0])
        names = ("_" + link.WORK_ENTRY, "_" + link.WORK_COUNTER)
        if copy_undef != {names[0]} or game_undef != {"_port_test_work@0"} or copy_def != game_def or \
                entry_def != set(names) or entry_undef != {"_port_test_work@0"}:
            print("FAIL winwork: the names: copy %s / %s, game object %s / %s, entry %s / %s" % (
                sorted(copy_def), sorted(copy_undef), sorted(game_def), sorted(game_undef), sorted(entry_def),
                sorted(entry_undef)))
            return 1
        image = wdir / "image.exe"
        q = link.run([lld, "/NOLOGO", "/MACHINE:X86", "/NODEFAULTLIB", "/SUBSYSTEM:CONSOLE", "/ENTRY:port_test_game",
                      "/MAP:" + str(image.with_suffix(".map")), "/OUT:" + str(image), str(port_o), str(entry[0]),
                      str(copy)])
        rows, owner = link.windows_map(image.with_suffix(".map"))
        if q.returncode or owner.get(names[1]) != "work-call.obj" or owner.get(names[0]) != "work-call.obj":
            print("FAIL winwork: the image with the entry: exit %s, %s; map %s" % (
                q.returncode, (q.stdout + q.stderr)[-300:], sorted(owner.items())[:8]))
            return 1
        unread = link.windows_work_call(wdir / "plan2", wrun, nm, [game_o], [], work="port_test_work")
        uncalled = link.windows_work_call(wdir / "plan3", wrun, nm, [game_o], [port_o], work="port_test_other")
        if unread[:2] != ({}, []) or "none of its names (_port_test_work@0)" not in unread[2] or \
                uncalled[:2] != ({}, []) or "no game object calls port_test_other" not in uncalled[2] or \
                (wdir / "plan2" / "work-call").exists():
            print("FAIL winwork: a plan with no definition %s; with no caller %s" % (unread, uncalled))
            return 1
        said.append("the COFF counting entry: the caller's copy names the entry, the entry jumps to the work "
                    "call, a linked image's map has both names; none with no definition or no caller")
    # the devices' fields as the Windows build lays them out, from a made-up map
    probe = link.load_probe()
    if probe is not None and getattr(probe, "WINDOWS_PORT_CC", None):
        names = sorted(set("_" + f[5] for f in link.PROGRESS_FIELDS))
        bases = dict((n, 0x500000 + 0x100000 * i) for i, n in enumerate(names))
        got, note = link.windows_progress_fields(probe, wdir / "fields", [(a, n) for n, a in bases.items()])
        part, part_note = link.windows_progress_fields(probe, wdir / "fields2", [(bases[names[0]], names[0])])
        want = [f[0] for f in link.PROGRESS_FIELDS]
        bad = [g for g in got if not any(bases[n] <= g[1] < bases[n] + 0x100000 for n in names) or
               g[2] not in ("<I", "<Q") or (g[2] == "<Q" and g[1] % 8)]
        if [g[0] for g in got] != want or note or bad or not part_note.startswith("not read: ") or \
                len(part) + len(part_note[len("not read: "):].split(", ")) != len(want) or \
                link.coff_section(wdir / "fields" / "progress" / "graphics-offsets.c", ".data") is not None:
            print("FAIL winwork: the devices' fields for Windows: %s (%s); with one object in the map %s (%s); bad %s" % (
                got, note, part, part_note, bad))
            return 1
        said.append("the devices' %d fields as the Windows build lays them out (%s), the others named as not "
                    "read when the map lacks their object" % (len(got), ", ".join(
                        "%s +%#x" % (g[0], g[1] % 0x100000) for g in got)))
    # the run's process found by its setting and its mapped image, and its counter read
    image_file, other_file = wdir / "image-run.exe", wdir / "other.exe"
    image_file.write_bytes(b"MZ" + bytes(2 * WINWORK_OFFSET - 2))
    other_file.write_bytes(b"MZ" + bytes(2 * WINWORK_OFFSET - 2))
    marker = "HALO2_PORT_ROOT=Z:" + str(wdir / "run" / "root")
    t0 = time.monotonic()
    reader = link.WindowsProgressReader(image_file, marker, [(link.WORK_LABEL, link.WINDOWS_BASE + WINWORK_OFFSET,
                                                              "<I")], t0)
    reader.start()
    child = subprocess.Popen([sys.executable, "-I", "-c", WINWORK_CHILD, str(image_file)],
                             env=dict(os.environ, HALO2_PORT_ROOT=marker.split("=", 1)[1]))
    found = None
    for _ in range(40):
        found = link.windows_image_process(image_file, marker)
        if found:
            break
        time.sleep(0.05)
    wrong_marker = link.windows_image_process(image_file, "HALO2_PORT_ROOT=Z:/no/such/run")
    wrong_image = link.windows_image_process(other_file, marker)
    child.wait()
    reader.join(5)
    reader.stop()
    values = [v[0] for t, v in reader.rows]
    summary = link.progress_summary([(link.WORK_LABEL, link.WINDOWS_BASE + WINWORK_OFFSET, "<I")], reader.rows)[0]
    first = next((t for t, v in reader.rows if v[0]), None)
    if not found or found[0] != child.pid or wrong_marker or wrong_image or not values or values[-1] != 3 or \
            values != sorted(values) or first is None or first < 0.5 or "3 calls by the end" not in summary:
        print("FAIL winwork: the run's process %s (want pid %d), with another setting %s, another image %s; "
              "read %s (%s); %s" % (found, child.pid, wrong_marker, wrong_image, reader.rows, reader.problem,
                                    summary))
        return 1
    said.append("a stand-in for the run's process found by its setting and its mapped image (not by another "
                "setting or image), its counter read while it ran: %s" % summary)
    # an orphan comes to link.py while it is the orphans' parent
    if link.child_subreaper(True):
        try:
            q = subprocess.run(["sh", "-c", "sleep 1 & echo $!"], capture_output=True, text=True)
            orphan = int(q.stdout.split()[0])
            with open("/proc/%d/stat" % orphan) as f:
                st = f.read()
            parent = int(st[st.rindex(")") + 2:].split()[1])
        except (OSError, ValueError, IndexError) as e:
            orphan, parent = None, str(e)
        finally:
            link.child_subreaper(False)
        reaped = False
        if orphan:
            try:
                reaped = os.waitpid(orphan, 0)[0] == orphan
            except ChildProcessError:
                pass
        if parent != os.getpid() or not reaped:
            print("FAIL winwork: an orphan's parent %s (want %d), reaped here %s" % (parent, os.getpid(), reaped))
            return 1
        said.append("an orphan came to this process while it was the orphans' parent")
    else:
        said.append("the orphans' parent skipped (the host does not take it)")
    shutil.rmtree(wdir, ignore_errors=True)
    print("ok   winwork: " + "; ".join(said))
    return 0


# windrives: the stand-in for the Wine command: "wine IMAGE", with the run's
# settings in its environment. It says how many files the drives held, adds
# a line to a file on each drive HALO2_PORT_TEST_DRIVES names, writes the
# frame file and its counts, and ends as a program that ran does
WINDRIVES_WINE = """#!%s -I
import os, sys
root = os.environ["HALO2_PORT_ROOT"]
if not root.startswith("Z:/") or not os.path.isfile(sys.argv[1]):
    sys.exit(90)
root = root[2:]
drives = [d for d in os.listdir(root) if len(d) == 1]
print("test: root " + root)
print("test: locale " + os.environ.get("LC_ALL", ""))
print("test: %%d files before" %% sum(len(n) for d in drives for t, s, n in os.walk(os.path.join(root, d))))
for d in os.environ["HALO2_PORT_TEST_DRIVES"]:
    os.makedirs(os.path.join(root, d), exist_ok=True)
    with open(os.path.join(root, d, "made.txt"), "a") as f:
        f.write("a run\\n")
frame = os.environ["HALO2_PORT_FRAME_FILE"]
for name in (frame, frame + ".txt"):
    with open(name[2:], "w") as f:
        f.write("x")
sys.stderr.write("port windows: start-up done; calling main\\n")
"""


def check_windows_drives(link, out):
    """The Windows run's console drives: windows_run with the
    stand-in for the Wine command above, its image and map made up. The
    number of failures (0 or 1)."""
    wdir = out / "windrives"
    if wdir.exists():
        shutil.rmtree(wdir)
    wdir.mkdir(parents=True)
    wine = wdir / "wine"
    wine.write_text(WINDRIVES_WINE % sys.executable)
    wine.chmod(0o755)
    win, kept = wdir / "windows", wdir / "kept"
    names = ("HALO2_PORT_TEST_DRIVES", "HALO2_PORT_DRIVE_N", "HALO2_PORT_DRIVE_U", "HALO2_PORT_DRIVE_Z")
    saved = dict((n, os.environ.pop(n)) for n in names if n in os.environ)

    def made_link(library, image, options=(), more=()):
        image.write_bytes(b"MZ")
        image.with_suffix(".map").write_text("")
        return subprocess.CompletedProcess([], 0, "", "")

    def one(drives, port_root=None, keep=False):
        if win.exists():
            shutil.rmtree(win)
        win.mkdir()
        os.environ["HALO2_PORT_TEST_DRIVES"] = drives
        args = argparse.Namespace(windows_run=5.0, press=[], pad_script=None, frame=0, sample=None, watch=[],
                                  script_body=[], windows_desktop=None, port_root=str(port_root) if port_root else None,
                                  keep_run_files=keep, interrupted=[])
        line = link.windows_run(args, argparse.Namespace(wine_ready=lambda: (str(wine), None)), None, win,
                                lambda cmd, **kw: subprocess.CompletedProcess([], 0, "", ""), made_link, "msvcrt",
                                [], {}, {}, {}, {})[0]
        rows = dict((r.split("\t")[0], r.split("\t")[2:4]) for r in (win / "run.txt").read_text().splitlines())
        log = (win / "run.log").read_bytes().decode("utf-8", "backslashreplace")
        said = re.findall(r"^test: (?:root (.*)|(\d+) files before)$", log, re.M)
        root = Path(port_root) if port_root else win / "run" / "root"
        return {"line": line, "rows": rows, "root": said[0][0] if said else None,
                "locale": re.findall(r"^test: locale (.*)$", log, re.M),
                "before": int(said[1][1]) if len(said) > 1 else None,
                "left": dict((str(p.relative_to(root)), len(p.read_text().splitlines()))
                             for p in sorted(root.rglob("*")) if p.is_file()) if root.exists() else None,
                "frames": sorted(p.name for p in (win / "run").glob("frame.bmp*"))}

    try:
        fresh = one("nz")
        first = one("nz", kept, True)
        kept.mkdir(exist_ok=True)
        (kept / "note.txt").write_text("not a drive\n")
        second = one("nz", kept, True)
        third = one("nuz", kept)
        # a folder named outside ASCII
        letters = wdir / "\u043f\u0430\u043f\u043a\u0430 \u0438\u0433\u0440\u044b"
        fourth = one("n", letters, True)
    finally:
        for n in names:
            os.environ.pop(n, None)
        os.environ.update(saved)
    own, there = os.path.relpath(win / "run" / "root", ROOT), os.path.relpath(kept, ROOT)
    bad = []

    def hold(what, got, want):
        if got != want:
            bad.append("%s: %r, expected %r" % (what, got, want))
    size = "1 file, 0.0 MB nominal"
    hold("a fresh run", [fresh[k] for k in ("root", "before", "left", "frames")],
         [str(win / "run" / "root"), 0, None, []])
    hold("its rows", [fresh["rows"].get("drives"), fresh["rows"].get("deleted")],
         [["n: %s, z: %s" % (size, size), own],
          ["deleted after reading: the drive folders n:, z: and the frame file", own]])
    hold("the first kept run", [first[k] for k in ("root", "before", "left", "frames")],
         [str(kept), 0, {"n/made.txt": 1, "z/made.txt": 1}, ["frame.bmp", "frame.bmp.txt"]])
    hold("its rows", [first["rows"].get("drives"), first["rows"].get("deleted")],
         [["n: %s, z: %s" % (size, size), there], None])
    hold("the second kept run", [second[k] for k in ("root", "before", "left")],
         [str(kept), 2, {"n/made.txt": 2, "note.txt": 1, "z/made.txt": 2}])
    hold("its drives row", second["rows"].get("drives"), ["n: %s, z: %s" % (size, size), there])
    hold("a run on the kept folder without --keep-run-files", [third[k] for k in ("before", "left", "frames")],
         [2, {"n/made.txt": 3, "note.txt": 1, "z/made.txt": 3}, []])
    hold("its deleted row", third["rows"].get("deleted"),
         ["deleted after reading: the drive folder u: and the frame file", there])
    hold("a run in a folder named in Cyrillic", [fourth[k] for k in ("root", "locale", "before", "left")],
         [str(letters), ["C.UTF-8"], 0, {"n/made.txt": 1}])
    hold("its drives row", fourth["rows"].get("drives"), ["n: " + size, os.path.relpath(letters, ROOT)])
    for what, got in (("fresh", fresh), ("first", first), ("second", second), ("third", third)):
        if "the drives after the run (%s): " % (own if what == "fresh" else there) not in got["line"] or \
                ("deleted after reading" in got["line"]) != (what in ("fresh", "third")):
            bad.append("the %s run's line: %r" % (what, got["line"]))
    # link.py itself: a --port-root that names a file, or nothing
    tag = ROOT / "build" / "port" / "link-test-root"
    if tag.exists():
        shutil.rmtree(tag)
    for value, words in ((str(kept / "note.txt"), "is not a folder"), ("", "no folder named")):
        q = subprocess.run([sys.executable, str(ROOT / "port" / "link.py"), "--compiler", "clang", "--tag", tag.name,
                            "--windows", "--windows-run", "5", "--port-root", value], capture_output=True, text=True,
                           cwd=str(ROOT), timeout=120)
        if q.returncode != 1 or words not in q.stderr or "Traceback" in q.stderr or tag.exists():
            bad.append("--port-root %r: exit %s, %r, its folder %s" % (
                value, q.returncode, q.stderr[-200:], "made" if tag.exists() else "not made"))
    if bad:
        print("FAIL windrives: " + "; ".join(bad))
        return 1
    shutil.rmtree(wdir, ignore_errors=True)
    print("ok   windrives: a Windows run's drives in a folder of its own, gone after it (%s); with --port-root and "
          "--keep-run-files the second run found the first's %d files, the program given the folder as a Z: path; "
          "without --keep-run-files %s, the drives there before the run kept with its writes, a loose file left; "
          "a folder named in Cyrillic found by its name, in a UTF-8 locale; "
          "--port-root with a file's name, or with none, refused before anything is made" % (
              fresh["rows"]["deleted"][0], second["before"], third["rows"]["deleted"][0]))
    return 0


def check_windows_sample(link, out):
    """The Windows run's samples and run.log, with no
    Windows program run: windows_run_log, windows_globals, WindowsCode, and
    WindowsSampler through WindowsProgressReader on a host process that
    stands in for the run's Wine process, then write_samples. The number of
    failures (0 or 1)."""
    if not hasattr(link, "WindowsSampler"):
        print("ok   winsample: skipped (port/link.py has no WindowsSampler)")
        return 0
    wdir = out / "winsample"
    if wdir.exists():
        shutil.rmtree(wdir)
    wdir.mkdir(parents=True)
    said = []
    # windows/run.log: each stream's last characters under plain headings,
    # the separators a harness reads the run folder's whole streams by, and
    # nothing written beside it (the run folder keeps them whole)
    lines = ["frame %06d \xe9\n" % i for i in range(link.RUN_LOG_KEEP // 10)]
    long_err = "".join(lines)
    keep = link.RUN_LOG_KEEP
    plain = link.windows_run_log("short\n", long_err)
    desk = link.windows_run_log("short\n", long_err, long_err)
    want = "--- standard output\nshort\n\n--- standard error\n%s\n" % long_err[-keep:]
    if plain != want or desk != want + "\n--- Wine's own standard error\n%s\n" % long_err[-keep:] or \
            lines[0] in plain or "the whole of it" in desk or \
            any((wdir / n).exists() for n in ("run-stdout.txt", "run-stderr.txt", "run-wine-stderr.txt")):
        print("FAIL winsample: windows/run.log's text: %r ... %r" % (plain[:80], desk[-80:]))
        return 1
    said.append("windows/run.log keeps each stream's last %d characters under plain headings (a desktop start's "
                "Wine stream after them), nothing written beside it" % keep)
    # the words for the streams it cut (windows_log_cut): each
    # one longer than it keeps, with its length and its whole file named;
    # none for streams that fit
    if hasattr(link, "windows_log_cut"):
        cut = link.windows_log_cut("short\n", long_err)
        cut_desk = link.windows_log_cut(long_err, "short\n", long_err)
        fits = (link.windows_log_cut("short\n", "short\n"), link.windows_log_cut("short\n", "", "short\n"),
                link.windows_log_cut("x" * keep, "x" * keep, "x" * keep))
        whole = "(%d characters, %d lines; the whole of it in windows/run/" % (len(long_err), len(lines))
        if not cut.startswith("run.log keeps the last %d characters of each stream" % keep) or \
                cut.count(whole) != 1 or "windows/run/stderr.txt)" not in cut or "standard output" in cut or \
                cut_desk.count(whole) != 2 or "windows/run/stdout.txt)" not in cut_desk or \
                "windows/run/wine-stderr.txt)" not in cut_desk or "program's standard error" in cut_desk or \
                fits != ("", "", ""):
            print("FAIL winsample: the words for the streams run.log cut: %r; %r; streams that fit: %r" % (
                cut, cut_desk, fits))
            return 1
        said.append("the streams it cuts named with their whole files (%s)" % cut[cut.index("so only"):])
    # the start-up's crash line (a stack
    # overflow now ends with it and status 3): read as a crash, the two
    # exceptions its filter treats on their own named in words, and its
    # note about the overflow's own thread not taken for the line
    if hasattr(link, "windows_exception_words"):
        line = ("port windows: crash: exception 0xc00000fd at 0x00412345 (image base 0x00400000); stack: "
                "0x00401234 0x00402345")
        c = link.WINDOWS_CRASH_RE.search("port windows: crash: the stack overflow's own thread did not end the "
                                         "program in time; the thread that overflowed ends it\n" + line + "\n")
        got = (c.groups() if c else None, link.windows_exception_words("c00000fd"),
               link.windows_exception_words("C0000005"), link.windows_exception_words("c0000094"),
               link.windows_exception_words("zz"), link.windows_end_kind(None, c, False, False, 3, False))
        want = (("c00000fd", "00412345", "00400000", None, None, "0x00401234 0x00402345"), "a stack overflow",
                "an access violation", "", "", "fault")
        if got != want:
            print("FAIL winsample: the start-up's crash line: %r (expected %r)" % (got, want))
            return 1
        said.append("the start-up's crash line read as a crash, a stack overflow and an access violation named")
    # the map's names: data names by their plain names, code names left out
    image_file, map_file = wdir / "image-run.exe", wdir / "image-run.map"
    image_file.write_bytes(b"MZ" + bytes(0x2000 - 2))
    map_file.write_text(winsample_map(link.WINDOWS_BASE))
    names = link.windows_globals(map_file)
    want = dict((n, link.WINDOWS_BASE + o) for n, o in (
        ("g_4e0001", WINSAMPLE_PLACES["value"]), ("port_test_pointer", WINSAMPLE_PLACES["pointer"]),
        ("g_game_time_globals", WINSAMPLE_PLACES["times"]), ("g_hs_threads", 0x1030), ("g_hs_expression_nodes", 0x1034), ("g_hs_functions_table", 0x1038)))
    code = link.WindowsCode(link.windows_map(map_file)[0])
    fn = code.function(link.WINDOWS_BASE + 0x18)
    if names != want or not fn or fn[0] != link.WINDOWS_BASE + 0x10 or "port_test_function" not in fn[1]:
        print("FAIL winsample: the map's names %s (want %s); the function at +0x18 %s" % (names, want, fn))
        return 1
    said.append("%d data names from a made-up map, its 2 code names left out, a function by address (%s)" % (
        len(names), fn[1]))
    # the samples, from a host process standing in for the run's Wine process
    specs = ["g_4e0001", "deep=port_test_pointer->8", "g_game_time_globals->%d" % link.GAME_TIME_OFFSET, "g_4e0999"]
    sampler = link.WindowsSampler(map_file, 0.2, None, specs)
    marker = "HALO2_PORT_ROOT=Z:" + str(wdir / "run" / "root")
    t0 = time.monotonic()
    reader = link.WindowsProgressReader(image_file, marker, [], t0, sampler)
    reader.start()
    child = subprocess.Popen([sys.executable, "-I", "-c", WINSAMPLE_CHILD % dict(
        WINSAMPLE_PLACES, offset=link.GAME_TIME_OFFSET), str(image_file)],
        env=dict(os.environ, HALO2_PORT_ROOT=marker.split("=", 1)[1]))
    child.wait()
    reader.join(5)
    reader.stop()
    values = [v for s, v in sampler.watched]
    times = [sc[0] for s, rows, sc, pic in sampler.samples if sc]
    snote, slines = link.write_samples(wdir, sampler, lambda a: "0x%x" % a, lambda f: True)
    kinds = [r[1] for r in slines]
    head = (wdir / "samples.tsv").read_text().splitlines()[0] if (wdir / "samples.tsv").exists() else ""
    wtsv = (wdir / "watch.tsv").read_text() if (wdir / "watch.tsv").exists() else ""
    if not values or values[-1] != [3, 0xabcd, 43] or len(sampler.watches) != 3 or \
            [v[0] for v in values] != sorted(v[0] for v in values) or not sampler.delta or \
            sampler.watch_bad != ["g_4e0999"] or "not in the image" not in sampler.watch_why.get("g_4e0999", "") or \
            not times or times[0] != 40 or times[-1] != 43 or head != "seconds\tgame time\tpicture" or \
            "game time" not in kinds or "watched" not in kinds or "0xabcd" not in wtsv or \
            "g_4e0001 changed 3 times" not in snote or "no thread's place" not in snote:
        print("FAIL winsample: watched %s, game times %s, image moved by %#x, not read %s; %s; rows %s; %s" % (
            values[-3:], times, sampler.delta, sampler.watch_bad, snote, kinds, reader.problem))
        return 1
    said.append("a stand-in for the run's process (its image moved by %#x) sampled %d times while it ran: "
                "a global counted to 3, a field through its pointer, the game time 40 to 43, a missing name "
                "not read; samples.tsv, watch.tsv and %d samples rows" % (sampler.delta, len(sampler.samples),
                                                                        len(slines)))
    # the threads' places on request
    if hasattr(link, "WindowsPlaceRequests"):
        bad = winsample_requests(link, wdir, said)
        if bad:
            print("FAIL winsample: the threads' places on request: %s" % bad)
            return 1
    shutil.rmtree(wdir, ignore_errors=True)
    print("ok   winsample: " + "; ".join(said))
    return 0


def winsample_requests(link, wdir, said):
    """check_windows_sample's part for the threads' places a Windows run's
    samples ask its start-up for, with no Windows program run:
    a made-up image with real calls in its code (winrequest_image) mapped
    by the stand-in process, and a stand-in for the start-up's requests
    thread (WinRequestAnswers) that leaves the second request unanswered.
    Each answered sample has the main thread in the image's code with its
    call chain (the port function's saved frame pointer starts the chain;
    the game function between it and the next link is found by its call,
    the stale return address there left out) and a thread outside the
    image; the unanswered one has a row with no thread; write_samples
    writes a row a thread, the main thread's functions by share and the
    requests' counts. Then requests no start-up answers: none is made after
    the third, and the request's file is taken away each time. Appends its
    words to said; returns what is wrong, or ''."""
    rdir = wdir / "requests"
    rdir.mkdir()
    image_file, map_file = rdir / "image-run.exe", rdir / "image-run.map"
    image_file.write_bytes(winrequest_image())
    map_file.write_text(winsample_map(link.WINDOWS_BASE, WINREQUEST_CODE))
    errs_file, request_file = rdir / "stderr.txt", rdir / "places-request"
    errs_file.write_text("port windows: start-up done; calling main\n")
    requests = link.WindowsPlaceRequests(request_file, errs_file, 0.3)
    sampler = link.WindowsSampler(map_file, 0.2, None, [], None, requests)
    marker = "HALO2_PORT_ROOT=Z:" + str(rdir / "run" / "root")
    answers = WinRequestAnswers(link, request_file, errs_file, image_file, marker, skip=(2,))
    reader = link.WindowsProgressReader(image_file, marker, [], time.monotonic(), sampler)
    answers.start()
    reader.start()
    child = subprocess.Popen([sys.executable, "-I", "-c", WINSAMPLE_CHILD % dict(
        WINSAMPLE_PLACES, offset=link.GAME_TIME_OFFSET), str(image_file)],
        env=dict(os.environ, HALO2_PORT_ROOT=marker.split("=", 1)[1]))
    child.wait()
    reader.join(5)
    reader.stop()
    answers.stop()
    with_rows = [s_ for s_ in sampler.samples if s_[1]]
    without = [s_ for s_ in sampler.samples if not s_[1]]
    want = ["port_test_present", "port_test_frame", "port_test_loop", "main"]
    wrong = []
    for seconds, rows, scripts, picture in with_rows:
        main_r = [r for r in rows if r[1]]
        other = [r for r in rows if not r[1]]
        chain = main_r[0][5] if main_r else []
        names = [(sampler.code.function(a - 1) or (0, "?"))[1] for a, how in chain]
        at = sampler.code.function(main_r[0][4]) if main_r else None
        if len(rows) != 2 or not main_r or main_r[0][0] != 0x24 or main_r[0][2] != link.WINDOWS_IN_IMAGE or \
                not at or "port_test_wait" not in at[1] or at[2] != "port__test.obj" or \
                len(names) != 4 or any(w not in n for w, n in zip(want, names)) or \
                [how for a, how in chain] != ["frame", "call", "frame", "frame"] or \
                other[0][2] != link.WINDOWS_OUTSIDE or other[0][5] or other[0][4] != 0x7bc3a0b1:
            wrong.append("%.2f s: %s" % (seconds, [(r[0], r[2], [(sampler.code.function(a - 1) or (0, hex(a)))[1]
                                                                   for a, how in r[5]]) for r in rows]))
    if not with_rows or wrong or not without or requests.answered != len(with_rows) or \
            requests.asked < requests.answered + 1 or requests.off or request_file.exists() or \
            not sampler.delta or not sampler.threads:
        return "%d samples with threads, %d without, %s; the start-up's stand-in saw %d and wrote %d; %s" % (
            len(with_rows), len(without), requests.words(), answers.seen, answers.written, wrong[:2])
    snote, slines = link.write_samples(rdir, sampler, sampler.where, lambda fn: (fn[2] or "").startswith("unknown_"))
    text = (rdir / "samples.tsv").read_text()
    lines = text.splitlines()
    main_lines = [l for l in lines if "\t0x00000024 (main)\t" in l]
    kinds = dict((r[1], r[2]) for r in slines)
    if not lines[0].startswith("seconds\tthread\tdoing\tat\tcalls") or len(main_lines) != len(with_rows) or \
            "\t%s\t_port_test_wait+0x4 (port__test.obj)\t_port_test_present+0x7 (port__test.obj) <- " % (
                link.WINDOWS_IN_IMAGE) not in main_lines[0] or "port_test_other" in text or \
            len([l for l in lines if "\tno thread's place (" in l]) != len(without) or \
            "0x7bc3a0b1" not in text or "the threads' places by the start-up on request" not in snote or \
            requests.words() not in snote or \
            "the main thread was in the image's code in %d of %d" % (len(with_rows), len(with_rows)) not in snote or \
            "port_test_frame" not in kinds.get("innermost game function", "") or \
            "port_test_loop" in kinds.get("innermost game function", "") or "100%" not in kinds.get("main thread", ""):
        return "samples.tsv %r ...; %s; rows %s" % (text[:400], snote, kinds)
    # the report's text without the lists, a line in each one's place
    whole = errs_file.read_text()
    lists, rest = link.windows_request_lists(whole, lambda l: "(request %d, %d lines)" % (l["number"], l["lines"]))
    if [l["number"] for l in lists] != list(range(1, len(lists) + 1)) or len(lists) != answers.written or \
            any(l["said"] != 2 or l["ended"] != 2 or len(l["places"]) != 2 or l["words"] != 64 for l in lists) or \
            "port windows: thread " in rest or rest.count("a line of the game's\n") != len(lists) or \
            rest.count("(request 1, 2 lines)\n") != 1 or not rest.startswith("port windows: start-up done"):
        return "the lists read back %s; the rest %r" % ([(l["number"], l["said"], l["ended"]) for l in lists], rest[:300])
    # requests nothing answers: none after the third, the file taken away
    alone_errs = rdir / "alone-stderr.txt"
    alone_errs.write_text("port windows: start-up done; calling main\n")
    alone = link.WindowsPlaceRequests(rdir / "alone-request", alone_errs, 0.05)
    got = [alone.ask() for _ in range(link.WINDOWS_REQUEST_TRIES + 2)]
    if any(g is not None for g in got) or alone.asked != link.WINDOWS_REQUEST_TRIES or alone.answered or \
            "answered none of the first %d" % link.WINDOWS_REQUEST_TRIES not in alone.off or \
            alone.file.exists() or alone.begin() or alone.late:
        return "requests nothing answers: %s, %s" % (got, alone.words())
    # answers that come late: the start-up answers, so the
    # requests go on after the third with a longer wait each time, and one
    # answered in time is read
    slow_errs = rdir / "slow-stderr.txt"
    slow_errs.write_text("port windows: start-up done; calling main\n")
    slow = link.WindowsPlaceRequests(rdir / "slow-request", slow_errs, 0.02)
    first = [slow.ask()]
    with open(slow_errs, "a") as f:
        f.write("\n".join(winrequest_lines(1, WINPLACES_BASE)) + "\n")
    first += [slow.ask() for _ in range(link.WINDOWS_REQUEST_TRIES)]
    grown, on = slow.wait, slow.begin()
    with open(slow_errs, "a") as f:
        f.write("\n".join(winrequest_lines(2, WINPLACES_BASE)) + "\n")
    if slow.file.exists():
        slow.file.unlink()
    got = slow.answer()
    longest = getattr(link, "WINDOWS_REQUEST_LONGEST", 10.0)
    slow.wait = longest * 0.9
    slow.begin()
    slow.answer(True)
    if any(first) or not on or slow.off or not got or got["number"] != 2 or slow.answered != 1 or slow.late != 1 or \
            abs(grown - 0.02 * 2 ** len(first)) > 1e-6 or slow.wait != longest or \
            "1 answer late and left out (the wait grown from 0.02 s to" not in slow.words():
        return "answers that come late: %s, going on %s, then %s; %s" % (first, on, got, slow.words())
    quiet = link.WindowsSampler(map_file, 0.2, None, [], None, alone)
    quiet.take(lambda addr, n: None, 0.0)
    quiet.poll(None, True)
    qnote, _ = link.write_samples(rdir / "quiet" if (rdir / "quiet").mkdir() is None else rdir, quiet,
                                  quiet.where, lambda fn: True)
    qhead = (rdir / "quiet" / "samples.tsv").read_text().splitlines()[0]
    if quiet.threads or qhead != "seconds\tgame time\tpicture" or "no thread's place is read" not in qnote or \
            "no more were made" not in qnote:
        return "a sampler whose requests nothing answers: %r, %s" % (qhead, qnote)
    said.append("the threads' places on request, from a stand-in for the start-up's requests thread and a made-up "
                "image with real calls: %s (the second left unanswered on purpose): each answered sample has the "
                "main thread in the image's code, called from %s (the game function between a port function's "
                "saved frame pointer and the next frame found by its call, a stale return address left out), and "
                "a thread outside the image; samples.tsv a row a thread; requests nothing answers stop after %d, "
                "the file taken away, and the samples keep the old form; an answer that comes late keeps them "
                "going, each wait twice the last" % (
                    requests.words(), " <- ".join(want), link.WINDOWS_REQUEST_TRIES))
    return ""


def check_output(link, out):
    """run.log and the whole-stream files (write_run_log): a standard
    output longer than run.log keeps is written whole, byte for byte, with
    run.log holding its end and naming the file; a short standard error
    stays in run.log alone; a later run whose output fits deletes the whole
    file. The number of failures (0 or 1)."""
    root = out / "output-root"
    if root.exists():
        link.shutil.rmtree(root)
    root.mkdir(parents=True)
    lines = ["line %06d \xe9\n" % i for i in range(link.RUN_LOG_KEEP // 8)]
    long_out = "".join(lines)
    note = link.write_run_log(root, "head", long_out, "short error\n")
    whole = root / "run-stdout.txt"
    log = (root / "run.log").read_bytes()
    ok = whole.exists() and whole.read_bytes() == long_out.encode("latin-1") and \
        log.startswith(b"head\n") and log.endswith(b"# standard error\nshort error\n") and \
        lines[-1].encode("latin-1") in log and lines[0].encode("latin-1") not in log and \
        b"run-stdout.txt" in log and not (root / "run-stderr.txt").exists() and \
        ("run-stdout.txt (%d lines)" % len(lines)) in note
    note2 = link.write_run_log(root, "head", "short\n", "")
    ok = ok and not whole.exists() and note2 == ""
    if not ok:
        print("FAIL output: note %r, then %r" % (note, note2))
        return 1
    # a run whose folder is named outside ASCII: link.py's own
    # line in UTF-8, the run's lines with the bytes it wrote (UTF-8 or
    # not), and a stream never cut inside a character
    folder = "\u043f\u0430\u043f\u043a\u0430 \u0438\u0433\u0440\u044b"
    said = ("root " + folder + "\n").encode("utf-8")
    fails = []
    link.write_run_log(root, "drives in " + folder, said.decode("latin-1"), "odd byte \xff\n")
    log = (root / "run.log").read_bytes()
    if log != b"drives in " + folder.encode("utf-8") + b"\n# standard output\n" + said + \
            b"\n# standard error\nodd byte \xff\n":
        fails.append("run.log is %r" % log)
    for more in range(4):
        long_line = (folder * link.RUN_LOG_KEEP).encode("utf-8")[:2 * link.RUN_LOG_KEEP - more]
        long_line = long_line.decode("utf-8", "ignore").encode("utf-8") + b"x" * more
        tail = link.log_tail(long_line.decode("latin-1")).encode("latin-1")
        try:
            tail.decode("utf-8")
        except UnicodeDecodeError as e:
            fails.append("a stream cut inside a character (%d more bytes): %s" % (more, e))
        if not long_line.endswith(tail) or not link.RUN_LOG_KEEP - 3 <= len(tail) <= link.RUN_LOG_KEEP:
            fails.append("the part kept is %d bytes, not the stream's end" % len(tail))
    link.shutil.rmtree(root)
    if fails:
        print("FAIL output: " + "; ".join(fails)[:600])
        return 1
    print("ok   output: %s; a later short run deleted it; a folder named in Cyrillic written in UTF-8, the run's "
          "own bytes as they were, no character cut in two" % note)
    return 0


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--compiler", choices=("gcc", "clang"), default="clang")
    ap.add_argument("--target", default=None)
    ap.add_argument("--no-rename", action="store_true",
                    help="link the Microsoft-named object as it is (shows the names check failing)")
    ap.add_argument("--jobs", type=int, default=8,
                    help="files the gamereach check compiles at once (default: 8)")
    ap.add_argument("--no-game-reach", action="store_true",
                    help="leave out the gamereach check (port/link/reach.py over every game file, about a "
                         "minute), for a quick check of the machinery alone")
    args = ap.parse_args()
    test_settings.own(ROOT / "build" / "port" / "link-test" / "root")
    link = load_link()
    probe = link.load_probe()
    if args.target is None:
        args.target = "msvc-elf" if "msvc-elf" in link.probe_attr(probe, "CLANG_TARGETS", {}) \
            else "i686-linux-gnu"
    ns = argparse.Namespace(compiler=args.compiler, target=args.target, std=None, cc=None,
                            host_headers=False, game_build=False)
    link.ensure_shims(probe)
    cmd, source = link.base_command(ns, probe)
    ms_names = args.compiler == "clang" and "msvc" in args.target
    # a Linux name does not record a function's result type, so its stand-in
    # cannot leave 0.0 on the x87 stack for a float result (the caller reads
    # an empty stack: not a number); a Microsoft name does
    cdecl_default = link.cdecl_default_of([c for c in cmd if c != "-fsyntax-only"])
    # GCC: the flags port/link.py adds for a GCC link's objects (object_flags)
    added = link.object_flags(ns, cmd) if hasattr(link, "object_flags") else []
    if added:
        source += ", the objects with " + " ".join(added)
    compile_cmd = [c for c in cmd if c != "-fsyntax-only"] + added + \
        ["-DPORT_TEST_FLOAT_RESULT=%d" % (1 if ms_names else 0),
         "-DPORT_TEST_FAKE=%d" % (1 if ms_names or cdecl_default else 0),
         "-DPORT_TEST_SAME_STATUS=%d" % SAME_STATUS]
    out = ROOT / "build" / "port" / "link-test"
    out.mkdir(parents=True, exist_ok=True)
    src = out / "calls.cpp"
    src.write_text(TEST_SOURCE)
    obj = out / "calls.o"
    p = link.run(compile_cmd + ["-c", "-o", os.path.relpath(obj, ROOT), os.path.relpath(src, ROOT)])
    if p.returncode != 0:
        print("the test file does not compile:\n" + p.stderr[-2000:])
        return 1
    src2 = out / "second.cpp"
    src2.write_text(SECOND_SOURCE)
    obj2 = out / "second.o"
    p = link.run(compile_cmd + ["-c", "-o", os.path.relpath(obj2, ROOT), os.path.relpath(src2, ROOT)])
    if p.returncode != 0:
        print("the second test file does not compile:\n" + p.stderr[-2000:])
        return 1
    print("compiled as a game file (%s)" % source)
    second = set(name for name, t, size in link.read_symbols(obj2) if t not in link.UNDEF_TYPES)
    missing = [name for name, t, size in link.read_symbols(obj) if t in link.UNDEF_TYPES
               and name.startswith(("port_test", "_port_test", "@port_test", "?", "_Z"))
               and name not in second]
    dem = link.demangle_all(missing)
    funcs, data = [], []
    for n in sorted(missing):
        d = dem.get(n, n)
        if ms_names and not n.startswith("?"):
            d = link.c_name(n)                # as port/link.py names them
        if "port_test_global" in d or "port_test_array" in d:
            data.append(n)
            continue
        pops, fret = link.callee_pops(n, d, ms_names, cdecl_default)
        funcs.append((n, d, "test", pops, fret))
    failures = 0
    unsure = [f for f in funcs if f[3] is None]
    if unsure and (ms_names or cdecl_default):
        print("FAIL: no argument size for %s" % ", ".join(f[1] for f in unsure))
        failures += 1
    drv = (["g++", "-m32"] if args.compiler == "gcc" else ["clang++", "--target=i686-linux-gnu"] +
           (["-fuse-ld=bfd"] if ms_names else []))
    asm = ["gcc", "-m32"] if args.compiler == "gcc" else ["clang", "--target=i686-linux-gnu"]

    # the stand-in objects: the argument places each creating call's
    # declaration gives (a C name's from the source text, as port/link.py
    # reads the game's and the port's headers)
    index = link.SourceIndex()
    index.scan_file(os.path.relpath(src, ROOT), TEST_SOURCE)
    tdefs = link.all_typedefs(index)
    fills = {}
    for f in funcs:
        if f[3] is not None:
            slots = link.fake_object_slots(f[0], f[1], ms_names, index, tdefs, cdecl_default)
            if slots:
                fills[f[0]] = slots
    makers = [f[1] for f in funcs if re.search(r"port_test_(cpp_|reg_)?make\b", f[1])]
    if (ms_names or cdecl_default) and sorted(f[1] for f in funcs if f[0] in fills) != sorted(makers):
        print("FAIL objects: argument places found for %s, expected %s" % (
            sorted(f[1] for f in funcs if f[0] in fills), sorted(makers)))
        failures += 1
    elif ms_names or cdecl_default:
        print("ok   objects: places for %s" % ", ".join("%s %s" % (link.strip_params(f[1]).split()[-1], [
            x if isinstance(x, str) else "%d(%%esp)" % x for x in fills[f[0]]]) for f in funcs if f[0] in fills))

    # the missing globals' sizes, as port/link.py measures them
    gl = []
    if data:
        rel = os.path.relpath(src, ROOT)
        items = [(n, link.name_parts(dem.get(n, n), n)[0] if n.startswith(("?", "_Z")) else link.c_name(n),
                  [rel]) for n in data]
        sizes = link.global_sizes(compile_cmd, out, items, 1)
        want = {"port_test_global": (4, "whole", rel), "port_test_array": (4, "element", rel)}
        for n, q, _ in items:
            got = sizes.get(n)
            exp = want.get(q.split("::")[-1])
            if got != exp:
                print("FAIL globals: %s measured %s, expected %s" % (q, got, exp))
                failures += 1
            else:
                print("ok   globals: %s measured %d bytes (%s)" % (q, got[0], got[1]))
            gl.append((n, got[0] if got and got[1] == "whole" else link.GLOBAL_FLOOR))
    # a type incomplete in the first file that uses the global: the next file
    shape = []
    for name, text in (("shape-first.cpp", SHAPE_FIRST), ("shape-second.cpp", SHAPE_SECOND)):
        (out / name).write_text(text)
        shape.append(os.path.relpath(out / name, ROOT))
    got = link.global_sizes(compile_cmd, out / "shape", [("shape", "port_test_shaped", shape)], 1).get("shape")
    if got != (20, "whole", shape[1]):
        print("FAIL globals: port_test_shaped measured %s, expected 20 bytes in %s" % (got, shape[1]))
        failures += 1
    else:
        print("ok   globals: port_test_shaped measured %d bytes in the second file (its type is incomplete "
              "in the first)" % got[0])

    # the link's names: a Microsoft-named object is linked as a renamed copy
    link_names, unlink, link_objs = {}, {}, [obj, obj2]
    if ms_names and not args.no_rename:
        keys = [os.path.relpath(o, ROOT) for o in (obj, obj2)]
        tables = dict((k, link.read_symbols(ROOT / k)) for k in keys)
        link_names, unlink = link.link_name_map(tables)
        if link_names:
            link_objs, note = link.rename_objects([obj, obj2], keys, tables, link_names,
                                                  out / "link-objects", 1)
            renamed = link_objs != [obj, obj2]
            print("ok   names: %s" % note if renamed else "FAIL names: " + note)
            failures += not renamed

    def build(mode):
        s = out / ("stand-ins-%s.s" % mode)
        s.write_text(link.standins_text(funcs, through=(mode in ("through", "globals")),
                                        globals_=gl if mode == "globals" else (),
                                        fills=fills if mode == "through" else None,
                                        names=link_names))
        so = out / ("stand-ins-%s.o" % mode)
        q = link.run(asm + ["-c", "-o", os.path.relpath(so, ROOT), os.path.relpath(s, ROOT)])
        if q.returncode != 0:
            return None, "the stand-ins do not assemble: " + q.stderr[-500:]
        image = out / ("calls-%s.elf" % mode)
        q = link.run(drv + ["-no-pie", "-o", os.path.relpath(image, ROOT), os.path.relpath(so, ROOT),
                            "-Wl,--warn-unresolved-symbols"] + [os.path.relpath(o, ROOT) for o in link_objs])
        if q.returncode != 0 or not image.exists():
            return None, "the link failed: " + q.stderr[-500:]
        return image, ""

    def run(image, *extra):
        r = subprocess.run([str(image)] + list(extra), capture_output=True, timeout=30,
                           stdin=subprocess.DEVNULL)
        return r.returncode, r.stderr.decode("latin-1")

    # through: every call returns, the stack is balanced, each is reported once in order
    image, why = build("through")
    if image is None:
        print("FAIL through: " + why)
        failures += 1
    elif not unsure:
        status, err = run(image)
        names = re.findall(r"port link: missing test: (.*) \[", err)
        order = [next((c for c in CALL_ORDER if re.search(r"\b%s\b" % c, n)), n) for n in names]
        fault = re.search(r"port link: signal .*", err)
        if fault:
            print("FAIL through: the run faulted after the calls (%s), so a stand-in left the stack "
                  "unbalanced" % fault.group(0))
            failures += 1
        elif status == SAME_STATUS:
            print("FAIL names: two classes' functions of one name were linked as one")
            failures += 1
        elif status == FAKE_STATUS:
            print("FAIL objects: a creating call did not hand back a fresh zero-filled block")
            failures += 1
        elif status != 0:
            bad = CALL_ORDER[status - 1] if 0 < status <= len(CALL_ORDER) else "?"
            print("FAIL through: the stack pointer moved across %s, the first that did (exit %d)" % (
                bad, status))
            failures += 1
        else:
            print("ok   through: the stack pointer is the same across all %d calls" % len(CALL_ORDER))
            if fills:
                print("ok   objects: each creating call handed back a fresh zero-filled block")
        if order != CALL_ORDER:
            print("FAIL through: reported %s, expected %s" % (order, CALL_ORDER))
            failures += 1
        else:
            print("ok   through: each call reported once, in order (%d reports)" % len(names))
    else:
        print("skip through: a Linux name records no convention, and this command %s" % (
            "keeps __stdcall and __fastcall" if link.conventions_kept([c for c in cmd if c != "-fsyntax-only"])
            else "has the fastcall default"))

    # stop: the first call ends the run and names its caller
    image, why = build("stop")
    if image is None:
        print("FAIL stop: " + why)
        failures += 1
    else:
        status, err = run(image)
        m = re.search(r"port link: missing test: (.*) \[(.*)\]\nport link: called from 0x([0-9a-f]{8})", err)
        if status == SAME_STATUS:
            print("FAIL names: two classes' functions of one name were linked as one")
            failures += 1
        elif status != link.STOP_EXIT or not m or "port_test_c" not in m.group(1):
            print("FAIL stop: exit %s, standard error %r" % (status, err[:300]))
            failures += 1
        else:
            syms = [(a, unlink.get(n, n)) for a, n in link.text_symbols(image)]
            name, off = link.symbol_at(syms, int(m.group(3), 16) - 1)
            if name and "port_test_calls" in link.demangle_all([name]).get(name, name):
                print("ok   stop: exit %d at %s, called from %s+0x%x" % (status, m.group(1), name, off))
            else:
                print("FAIL stop: the caller maps to %s" % name)
                failures += 1

        # fault: a missing global is at address 0
        status, err = run(image, "fault")
        f = link.FAULT_RE.search(err)
        if status != link.STOP_EXIT or not f or int(f.group(1), 16) != 11 or int(f.group(3), 16) >= 0x1000:
            print("FAIL fault: exit %s, standard error %r" % (status, err[:300]))
            failures += 1
        else:
            syms = [(a, unlink.get(n, n)) for a, n in link.text_symbols(image)]
            name, off = link.symbol_at(syms, int(f.group(2), 16))
            sig, ip, addr, ferr, ftrap = (int(x, 16) if x else None for x in f.groups())
            note = link.fault_note(sig, ip, addr, ferr, ftrap, len(data))
            if link.fault_access(sig, ferr, ftrap) != "read" or "missing global" not in note:
                print("FAIL fault: error 0x%s, trap 0x%s read as %r" % (f.group(4), f.group(5), note))
                failures += 1
            else:
                print("ok   fault: signal 11 in %s+0x%x: %s" % (name, off, note))

        # traps without an address: the compiler's unreachable trap and an
        # aligned SSE store to an address that is not aligned, named from
        # the faulting instruction
        for mode, sig_want, trap_want, op_want, words in (
                ("unreachable", 4, link.INVALID_OPCODE_TRAP, "ud2", "unreachable"),
                ("aligned", 11, link.PROTECTION_TRAP, "movaps", "16-byte aligned")):
            status, err = run(image, mode)
            f = link.FAULT_RE.search(err)
            if status != link.STOP_EXIT or not f:
                print("FAIL %s: exit %s, standard error %r" % (mode, status, err[:300]))
                failures += 1
                continue
            sig, ip, addr, ferr, ftrap = (int(x, 16) if x else None for x in f.groups())
            insn = link.instruction_at(image, ip)
            note = link.fault_description(link.RunNames(image, unlink), err, f)[2]
            # the aligned store's operand: named from the registers the
            # handler reports, 4 bytes into the 16-byte aligned array
            if mode == "aligned" and not ("port_test_bytes+0x4 " in note and "4 bytes past a 16-byte" in note):
                words = "port_test_bytes+0x4 (4 bytes past a 16-byte boundary)"
            if sig != sig_want or ftrap != trap_want or not insn or insn.split()[0] != op_want or \
                    words not in note:
                print("FAIL %s: signal %d, trap %s, instruction %r read as %r" % (mode, sig, ftrap, insn, note))
                failures += 1
            else:
                print("ok   %s: signal %d, trap %d at `%s`: %s" % (mode, sig, ftrap, insn, (
                    note[:90] if mode != "aligned" else note[note.index("the operand"):])))

        # abort: a run that stops itself (the port runtime's refusal of a
        # release) is reported with its stack, the address it refused named
        # as the image's global, the caller as the image's function, and
        # where it stopped (outside the image's code) by the run's memory map
        maps = []
        status, outs, err = link.run_image(image, out, 10, ["refuse"], maps=maps)
        f = link.FAULT_RE.search(err)
        if status != link.STOP_EXIT or not f or int(f.group(1), 16) != link.ABORT_SIGNAL:
            print("FAIL abort: exit %s, standard error %r" % (status, err[-300:]))
            failures += 1
        else:
            rn = link.RunNames(image, unlink, {}, maps)
            sig, ip, note = link.fault_description(rn, err, f)
            at = rn.where(ip)
            if "stopped itself" not in note or "port_test_bytes+0x10 " not in note or \
                    "port_test_calls" not in note or "outside the image's code: in " not in at:
                print("FAIL abort: %r, stopped at %s (%d mappings read)" % (note, at, len(maps)))
                failures += 1
            else:
                words = [int(w, 16) for w in re.findall(r"port link: stack 0x([0-9a-f]{8})", err)]
                hf = [re.sub(r"^.*the host library (\S+)\+0x[0-9a-f]+ \(after its exported (\S+?)\+.*$", r"\1 \2", h)
                      for h in rn.host_frames(words)]
                print("ok   abort: %s; stopped in %s%s" % (
                    note[note.index("refused"):].split(" (the return")[0], at.split(": in ", 1)[1][:-1],
                    "; host frames: " + ", ".join(hf) if hf else ""))

        # chain: a null write under a function with a 2 KB frame. The
        # stack's top words end inside that frame; the frame pointer chain
        # the handler follows names every caller up to main
        status, err = run(image, "chain")
        f = link.FAULT_RE.search(err)
        rn = link.RunNames(image, unlink)
        chain = [link.short_place(w).split("+")[0] for w in link.frame_chain(rn, err)]
        in_words = [link.short_place(rn.where(a - 1)).split("+")[0] for a in
                    (int(w, 16) for w in re.findall(r"port link: stack 0x([0-9a-f]{8})", err))
                    if rn.in_code(a - 1) and any(lo < a <= hi for lo, hi in rn.ranges)]
        want = ["port_test_chain_outer", "port_test_calls", "main"]
        if status != link.STOP_EXIT or not f or chain != want or "port_test_calls" in in_words:
            print("FAIL chain: exit %s, the frame pointer chain %s (expected %s), the stack words' code %s" % (
                status, chain, want, in_words))
            failures += 1
        else:
            print("ok   chain: a fault under a 2 KB frame: the %d stack words name %s, the frame pointer chain "
                  "%s" % (link.STACK_WORDS, ", ".join(in_words) or "no caller", " <- ".join(chain)))

        # overflow: a stack
        # overflow on a thread with an alternate signal stack (the port
        # runtime gives each of its threads one) is reported whole: the
        # handler asks for that stack, and its stack words begin at the page
        # past the missing one (from the stack pointer they would fault
        # again in the handler, and the kernel would end the run with no
        # more lines). The control, with no alternate stack, still ends by
        # the signal with no report: the kernel has nowhere to put the
        # handler's frame
        status, err = run(image, "overflow")
        f = link.FAULT_RE.search(err)
        rn = link.RunNames(image, unlink)
        chain = [link.short_place(w).split("+")[0] for w in link.frame_chain(rn, err)]
        words = [int(w, 16) for w in re.findall(r"port link: stack 0x([0-9a-f]{8})", err)]
        note = link.fault_description(rn, err, f)[2] if f else ""
        rm = link.REGISTERS_RE.search(err)
        esp = int(rm.group(5), 16) if rm else None
        # a call at a page's first byte: the word it writes is in
        # the page below the stack pointer's. The stack's place is random,
        # so runs until one ends so, 600 at most, each named an overflow
        # with its words from the page past the missing one
        edge, unnamed = 0, []
        for n in range(600):
            q = subprocess.run([str(image), "overflow"], capture_output=True, stdin=subprocess.DEVNULL)
            text = q.stderr.decode("latin-1")
            g, gm = link.FAULT_RE.search(text), link.REGISTERS_RE.search(text)
            if not g or not gm:
                unnamed.append(text[:200])
                break
            at_edge = int(gm.group(5), 16) & 0xfff == 0
            edge += at_edge
            if at_edge or n == 0:
                said = link.fault_description(rn, text, g)[2]
                if "a stack overflow" not in said or at_edge and "a missing page just below the stack" not in said or \
                        len(re.findall(r"port link: stack 0x[0-9a-f]{8}", text)) != link.STACK_WORDS:
                    unnamed.append(said)
            if edge:
                break
        plain_status, plain_err = run(image, "overflow", "plain")
        if status != link.STOP_EXIT or not f or int(f.group(1), 16) != 11 or len(words) != link.STACK_WORDS or \
                len(chain) < 8 or set(chain) != {"port_test_overflow"} or "a stack overflow" not in note or \
                esp is None or not (int(f.group(3), 16) >> 12) >= (esp - 4 >> 12) or unnamed:
            print("FAIL overflow: exit %s, %d stack words, the frame pointer chain %s, read as %r; at a page's first "
                  "byte %s; standard error %r" % (status, len(words), chain[:4], note, unnamed, err[-300:]))
            failures += 1
        elif plain_status != -11 or "port link: signal" in plain_err:
            print("FAIL overflow: with no alternate stack the run ended with %s and %r (expected the signal, no "
                  "report)" % (plain_status, plain_err[-200:]))
            failures += 1
        else:
            print("ok   overflow: a stack overflow on a thread with an alternate signal stack is reported whole "
                  "(%d stack words, %d frames of port_test_overflow): %s; with no alternate stack the run still "
                  "ends by signal 11 with no report; %s" % (
                      len(words), len(chain), note, "a call at a page's first byte, the fault in the page below, named "
                      "one too (run %d)" % (n + 1) if edge else "no call at a page's first byte in %d runs" % (n + 1)))

    # alignment: every global at its object's alignment in the image, the
    # 16-byte aligned one listed (port/link.py's alignment.tsv)
    image, why = build("stop")
    if image is not None:
        arows, achecked, aobjs = link.alignment_check(image, [(obj, "calls.cpp"), (obj2, "second.cpp")], unlink)
        table = link.object_alignments(obj)
        al = dict((link.demangle_all([r[0]]).get(r[0], r[0]), r) for r in arows)
        hit = [r for n, r in al.items() if "port_test_aligned" in n]
        plain = [a for n, a in table.items() if "port_test_plain" in link.demangle_all([n]).get(n, n)]
        if not hit or hit[0][3] != 16 or not hit[0][5] or hit[0][4] % 16 or any(not r[5] for r in arows) or \
                not plain or plain[0][0] < 4:
            print("FAIL alignment: rows %s, port_test_plain %s" % (arows, plain))
            failures += 1
        else:
            print("ok   alignment: %d globals checked; port_test_aligned at 16 bytes in its object and at 0x%x in "
                  "the image; none moved off its object's alignment" % (achecked, hit[0][4]))

    # globals: with their stand-ins the same read gives zero
    image, why = build("globals")
    if image is None:
        print("FAIL globals: " + why)
        failures += 1
    elif len(gl) != 2:
        print("FAIL globals: %d missing globals found, expected 2" % len(gl))
        failures += 1
    else:
        status, err = run(image, "fault")
        if status != 0 or "port link: signal" in err:
            print("FAIL globals: exit %s, standard error %r" % (status, err[:300]))
            failures += 1
        else:
            print("ok   globals: the reads give zero with %s" % ", ".join("%d bytes" % b for n, b in gl))
        # null: no missing global is at 0 here, so a low address is a null pointer's
        status, err = run(image, "fault", "null", "write")
        f = link.FAULT_RE.search(err)
        if status != link.STOP_EXIT or not f or int(f.group(1), 16) != 11 or int(f.group(3), 16) != 0x14:
            print("FAIL null: exit %s, standard error %r" % (status, err[:300]))
            failures += 1
        else:
            sig, ip, addr, ferr, ftrap = (int(x, 16) if x else None for x in f.groups())
            note = link.fault_note(sig, ip, addr, ferr, ftrap, 0)
            if link.fault_access(sig, ferr, ftrap) != "write" or "past a null pointer" not in note or \
                    "no missing global" not in note:
                print("FAIL null: error 0x%s, trap 0x%s read as %r" % (f.group(4), f.group(5), note))
                failures += 1
            else:
                print("ok   null: %s" % note)

    # time: a run still going at the time limit reports where it was
    image, why = build("stop")
    if image is not None:
        spin = []
        status, outs, err = link.run_image(image, out, 2, ["fault", "spin"], threads=spin)
        f = re.search(r"port link: signal 0x([0-9a-f]{8}) at 0x([0-9a-f]{8})", err)
        syms = [(a, unlink.get(n, n)) for a, n in link.text_symbols(image)]
        name = link.symbol_at(syms, int(f.group(2), 16))[0] if f else None
        if status is not None or not f or int(f.group(1), 16) != link.TIME_SIGNAL or \
                "port_test_calls" not in (link.demangle_all([name]).get(name, name) if name else ""):
            print("FAIL time: exit %s, standard error %r" % (status, err[:300]))
            failures += 1
        else:
            print("ok   time: at the time limit the run was in %s" % name)
        # a thread running at the time limit gives no registers; read again
        # with the run stopped, it gives where it was
        main_s = [t for t in spin if t[1]]
        pname = link.symbol_at(syms, main_s[0][4])[0] if main_s and main_s[0][4] is not None else None
        if not main_s or main_s[0][2] != -1 or \
                "port_test_calls" not in (link.demangle_all([pname]).get(pname, pname) if pname else ""):
            print("FAIL stopped: the running main thread read as %s" % (main_s[0][:5] if main_s else None,))
            failures += 1
        else:
            print("ok   stopped: the main thread, running at the time limit, read with the run stopped: in %s" %
                  link.demangle_all([pname]).get(pname, pname))
        snaps = []
        status, outs, err = link.run_image(image, out, 2, ["fault", "wait", "in", "a", "call"], threads=snaps)
        main_t = [t for t in snaps if t[1]]
        found = []
        if main_t and main_t[0][5]:
            data = main_t[0][5]
            for i in range(0, len(data) - 3, 4):
                a = int.from_bytes(data[i:i + 4], "little")
                n, off = link.symbol_at(syms, a - 1)
                if n and off < 0x10000 and any(lo < a <= hi for lo, hi in link.exec_ranges(image)):
                    found.append(link.demangle_all([n]).get(n, n))
        if status is not None or not main_t or main_t[0][2] != 29 or "main" not in found:
            print("FAIL threads: exit %s, main thread %s, code on its stack %s" % (
                status, main_t[0][:5] if main_t else None, found[:6]))
            failures += 1
        else:
            print("ok   threads: at the time limit the main thread was %s, with %s on its stack (%d threads)" % (
                link.WAIT_WORDS.get(main_t[0][2]), ", ".join(found[:3]), len(snaps)))

    # sample: a run sampled while it goes (--sample)
    if image is not None:
        failures += check_sample(link, out, image, unlink)
    # bodies: --script-body's reading and file, from a made-up memory
    failures += check_script_bodies(link)
    # runline: the port runtime's stack overflow line, read with no run
    failures += check_runtime_overflow(link)
    # stacklimit: --stack-limit's run limit and refusals, with no game run
    failures += check_stack_limit(link, out)
    # exit: the end of a run skips the game's exit-time destructors (port/link/start.cpp)
    failures += check_exit(link, compile_cmd, out, drv, ms_names and not args.no_rename)
    failures += check_link_killed(link, out)
    # timeend: a run at the time limit ends through exit (port/link/time_limit.c)
    failures += check_time_end(link, compile_cmd, out, drv, asm, args.compiler, ms_names and not args.no_rename)
    # threadstack: host code's threads get the runtime's alternate signal stack (port/link/thread_start.c),
    # and time_limit.c's thread reports its faults
    failures += check_thread_stack(link, compile_cmd, out, drv, asm, args.compiler, ms_names and not args.no_rename)
    # signalend: a signal from outside ends a run through exit, then by that signal (time_limit.c, start.cpp)
    failures += check_signal_end(link, compile_cmd, out, drv, asm, args.compiler, ms_names and not args.no_rename)
    # bridge: a Linux-named link reaches the port's Microsoft names (linux_names)
    if not ms_names:
        failures += check_bridge(link, compile_cmd, out, drv, asm, args.compiler)
        # members: the objects and members of classes in such a link
        failures += check_members(link, compile_cmd, out, drv, asm, args.compiler)
    elif not args.no_rename:
        # replaced: a port file's function in the place of a game's with a decorated name
        failures += check_replaced(link, compile_cmd, out, drv, asm)
    # runtime: the game's C runtime calls, through port/link/game_runtime.c (and --count-calls)
    failures += check_runtime(link, compile_cmd, out, drv, asm, args.compiler, ms_names)
    # standin: a stand-in for a global nothing in the source sets (--stand-in)
    failures += check_loops(link, compile_cmd, out, args.compiler)
    failures += check_reach(link, compile_cmd, out, args.compiler)
    # gamereach: the game's own variables reached past their end, held to the known list
    failures += check_game_reach(link, probe, args, out)
    failures += check_standin(link, compile_cmd, out, drv, ms_names and not args.no_rename)
    # standown: a stand-in whose global the game source fills itself (stand_in_own_answers)
    failures += check_stand_in_own(link, out)
    # settings: the caller's settings of the port's, which reach no check's program
    failures += check_settings(link, out)
    # network: which runs are on the network
    failures += check_network(link)
    # files: the file trace of a run (--trace-files)
    failures += check_files(link, out, asm)
    # progress: what a run reached, read from the devices' counters (--run)
    failures += check_progress(link, out)
    failures += check_work_call(link, compile_cmd, out, drv, asm)
    # pad: the scripted gamepad (--press)
    failures += check_pad(link, out)
    # portopt: the port's own C files at another optimisation level (--port-opt)
    failures += check_portopt(link, out)
    failures += check_nopic(link, out)
    failures += check_early(link, out)
    # hostfp: the port's own C files in SSE2 arithmetic unless their folder names its own (--host-fp)
    failures += check_split_debug(link, out, asm)
    # ownlibs: the host's C++ and compiler support libraries, linked into the program
    failures += check_own_libraries(link, out, drv)
    # chains: the samples' call chains, worked out once the run goes on (--sample-chains)
    failures += check_sample_chains(link, out, asm)
    failures += check_hostfp(link, out)
    # windows: the Windows mode's own parts (--windows), with no Windows program run
    failures += check_windows(link, out)
    # winwork: the Windows run's own parts: Z: settings, the ended row, the work call counted
    failures += check_windows_work(link, out)
    # windrives: the Windows run's console drives (--port-root, --keep-run-files)
    failures += check_windows_drives(link, out)
    # winsample: the Windows run's samples (--sample, --watch) and its long streams whole
    failures += check_windows_sample(link, out)
    # winplaces: the threads' places the Windows start-up writes at its time limit
    failures += check_windows_places(link, out)
    # winmissing: a name a port file refers to that a Windows image lacks fails the step
    failures += check_windows_missing(link, out)
    # samplecmd: --sample-command's call after each sample of a Linux run
    failures += check_sample_command(link, out)
    # samplemod: --sample-module's calls with each sample's view, and the run's streams
    failures += check_sample_module(link, out, image, unlink)
    # watchadd: the watches added while a run goes (--watch-file, view.watch)
    failures += check_watch_growth(link, out, image, unlink)
    # reuse: --reuse's comparison of commands and times, and the Windows run's wait at Ctrl+C
    failures += check_reuse(link, out)
    # names: the names two files give different meanings (bodies.tsv, --reach's signatures.tsv)
    failures += check_names(link, compile_cmd, out, drv, args.compiler, ms_names)
    # inside: the globals whose address lies inside another file's record (port/link/inside.py)
    failures += check_inside(link, probe, compile_cmd, out, drv, ms_names)
    failures += check_past(link, compile_cmd, out)
    # refused: the files a compiler refuses, not tried again with --reuse
    failures += check_refused(link, compile_cmd, out, args.compiler)
    # data: what the program says of the game's data folder at its start (port/link/data_folder.c)
    failures += check_data(link, out, args.compiler)
    if ms_names:
        # windata: the same from a Windows program, and the start file of a Windows PC's folder
        failures += check_data_windows(link, probe, out)
        # winnames: the names a Windows image of the port's own files lacks, with each C library
        failures += check_windows_names(link, probe, out, args.jobs)
    # player: port/window/demo.py's one command builds the optimised program
    failures += check_player_command(link, out)
    # symbols: the objects' symbols read without nm and readelf, and the renamed copies --reuse keeps
    failures += check_symbols(link, out)
    # worklist: which undefined names wait for a file of the platform's
    failures += check_work_list(link)
    # sources: the source index from the record an earlier link left, and the questions --reuse asks
    failures += check_sources(link, out)
    # leftout: the port files a link leaves out, and Ctrl+C as a run ends by itself
    failures += check_leftout(link, out)
    # source: a port file built from a scratch form (--source)
    failures += check_source(link, out)
    # a Windows program's details, read back as the system reads them
    failures += check_version_resource(link)
    # output: a long standard output kept whole beside run.log
    failures += check_output(link, out)
    # cleanup: the run's generated files deleted once read, and the frame's numbers
    failures += check_cleanup(link, out)
    # tools: a missing tool stops port/link.py at once with a plain line (--check-tools)
    failures += check_tools(link, probe, out, args)
    print("%d failures" % failures)
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
