# On Windows

The rule for names, the program's start, and the layer that lets the port's host code be written once for both systems.

## On Windows: the runtime's own names

41 of the calls the runtime gives the game, and 5 of `port/online/`'s, are exported by Windows's own libraries under
the same names, and do something else there: they would open a real drive for `d:\`. How the port's own are bound:

1. **Link order.** The port's objects go on the link line as objects, before any import library. A linker takes an
   import library's member only for a name still undefined.
2. **Nothing imports a namesake.** An object that imports one (`__imp__Sleep@4`) makes `lld-link` stop with "duplicate
   symbol", so a wrong binding cannot pass silently. Host code reaches the system through other names only: Windows
   calls the game does not use, the wide forms for files, or `GetProcAddress`.
3. **The platform headers never mark these calls `dllimport`.**

`test.py --windows` makes import libraries from DLL export lists. It checks the link map for all 46 names and that an
object which imports `Sleep` stops the link. Host code outside the runtime follows the same rule.

## The program's start on Windows

`windows/start.c` is the image's entry point (`/ENTRY:port_windows_start`). It stands in for the static part of
Microsoft's C library, so a Windows build needs the C library DLL and the system's DLLs alone, through import
libraries. In order it:

1. sets the crash report, and keeps room on the main thread's stack for one after a stack overflow;
2. gets the program its fixed places, with a new start where one is needed;
3. asks for the 1 ms timer, also with the window hidden, and for no window when a drive is not ready;
4. has the C library make the arguments and the environment, and handles the text window's events;
5. runs the constructors, by their priorities, calls `main`, and `exit` with its result.

- **The manifest** is in `start.c`'s own assembler lines, so no resource compiler is needed: UTF-8 for the plain calls,
  long paths, and the caller's rights. `lld-link` takes the resources of one object, so the details of a build with a
  name are there too, and an icon would have to be.
- **A player's start** goes to `launch_windows.c` as soon as the arguments are there ([Started by a
  player](#started-by-a-player)).
- **`exit` and `on_exit`.** `start.c` defines both: Windows's C libraries have no `on_exit`, and
  `port/link/start.cpp` ends a run with it. Nothing may import the DLL's `exit`. One thread ends
  the program; another that calls `exit` waits, and the graphics backend ends before the exit-time functions.
- **The link:** `port/probe.py`'s `WINDOWS_LINK_FLAGS`, the port's objects first (with `start_msvcrt.c` or
  `start_ucrtbase.c`, by the C library), then the C library's import library, then `kernel32`, `ntdll`, `winmm` and
  `ws2_32`.

### Started by a player

`launch_windows.c` takes over when a player starts the program: with a double click, by its name in a player's folder,
or through `play.cmd`, which says so in `HALO2_PORT_START_FILE`. Every tool here sets `HALO2_PORT_WINDOW` or gives the
program no text window of its own, and starts the game itself.

This process is not the game. It starts the program twice more, for the look at the player's copy, which prints its
folder, and for the game with that folder, and waits in the text window. So an end that the game cannot report itself, a
graphics driver's or Windows's, is still told in plain words. (That Windows did not let the program begin, or that it is
of another build, only `play.cmd` can say.) The status is 0, or 1 when it has said what went wrong. It also

- takes a copy that is dropped on the program (`play.cmd` hands on the whole line it was started with, since the command
  interpreter breaks a name with `&` in it), and chooses the window, the graphics card, the sound and, with a folder
  `drives` beside the program, the place of the saves, all behind the player's settings file;
- keeps `log.txt`, the last game's `log-before.txt`, `output.txt` and `window.txt` beside the program. It holds the log
  open, so a second start from the folder finds the first one and ends.

**The text window** goes away with the game after a double click, unless something went wrong or could be better: a
damaged file, a full or missing disk, no memory addresses left, the processor in the graphics card's place, no sound, no
music, a line or a key in the settings file that is of no use. Then it says so and stays until Enter is pressed;
`play.cmd` keeps it each time. The program is linked as one for a text window, since the copy's progress is read there
too, Ctrl+C ends a game whose window never came, and the tests, a launcher and the command interpreter wait for its end.

## The host layer for the port's other folders

Host code for graphics, sound, the window and the network is written against C and POSIX names. `windows/` has one small
header for each such header they include, and each includes `host_windows.h`. A Windows build puts
`-Iport/runtime/windows` first, compiles the file as it is and links it with the host layer's three files
(`WINDOWS_HOST_LAYER` in `test.py`). It gives them:

- files and folders, with `rename` over an existing file, reads and writes at an offset, and times to 100 ns;
- threads, mutexes, conditions, sleeps on the steady clock, a thread's processor time, and the number of processors
  (`sysconf`);
- prints to any stream (`snprintf` by C99's rule), the float forms of the maths calls, and the ones the 32-bit DLLs
  lack (`log2`, `exp2`, `lrint` and their like);
- `dlopen`, `dlsym`, `dlclose` over the system's loader. A Windows library's calls are standard calls, so the
  pointer's type must say `__stdcall`. There is no `dlerror`, no `openat`, no new process and no `mmap` (use
  `host_memory.h`).

### What a Windows PC does and Wine does not show

The host layer, the start-up and `memory.c` follow what Windows documents. `windows/strict_system.c` plays such a
Windows in the host layer's test:

| On a Windows PC | What the port does |
| --- | --- |
| a folder's name may have letters the system's code page lacks | names go to the system in its own 16-bit form, and the program's code page is UTF-8 |
| a plain path ends at 260 characters | a long one goes in the longer form (`\\?\`) |
| `aux`, `nul`, `com1` name devices; a dot or space at a name's end is dropped | such a name goes in the longer form, but for a name alone |
| an open file cannot be deleted, or its name be taken | the runtime's opens allow both; a rename goes by POSIX's rule, or moves the old file aside first |
| a deleted file that is open elsewhere keeps its name for a while | told apart by the system's own status, and tried again |
| a scanner or a backup holds a new file for a moment | tried again, four times in 71 ms at most |
| a read-only file is not deleted | the mark is taken off first |
| the C library has room for so many open files | an open that finds none changes nothing on the disk |
| a sleep or a timed wait may end one tick early | it goes on to its end |
| an empty drive's top folder lists nothing | it is an empty folder |
| a disk that fills up may take a part of a write, which under Wine the C library calls a failure, for an older call's reason | the part counts as written, and the next write fails for want of room |
| the C library may end the program for an `fopen` mode it does not know | the mode is read here; an unknown one fails |

It needs a 64-bit Windows, and version 1903 of Windows 10 or later for letters outside the code page. An older one has
every call the port imports, but nobody has started the game there.
