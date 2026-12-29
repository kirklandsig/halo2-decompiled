# On Windows

How the Windows program starts, how it keeps the game's calls apart from Windows's, how a player's folder gets a
newer build, and how the same host code can run on Linux and Windows.

## On Windows: the runtime's own names

Windows's libraries export 41 of the runtime's calls and 5 of `port/online/`'s under the same names. Some do
different things. For instance, Windows would look for `d:\` on a real drive. Three rules make sure the game
gets the port's calls.

1. **Link order.** The port's objects go on the link line as objects, before any import library. A linker takes an
   import library's member only for a name still undefined.
2. **Nothing imports a namesake.** An object that imports one (`__imp__Sleep@4`) makes `lld-link` stop with "duplicate
   symbol", so a wrong binding cannot pass silently. Host code reaches the system through other names only: Windows
   calls the game does not use, the wide forms for files, or `GetProcAddress`.
3. **The platform headers never mark these calls `dllimport`.**

From the repository's root run `python3 port/runtime/test.py --windows`. It makes import libraries from DLL export
lists. Look for `46 of 46 namesakes defined by the port's objects`, `imported: none` and a line saying that an
object importing `Sleep` stops the link. Host code outside the runtime follows the same rule.

## The program's start on Windows

`windows/start.c` is the image's entry point (`/ENTRY:port_windows_start`). Its parts are the `start_*.h`
beside it, one subject each, which it includes: the program's start is one object. It stands in for the
static part of Microsoft's C library, so a Windows build needs the C library DLL and the system's DLLs alone,
through import libraries. In order it:

1. sets the crash report, and keeps room on the main thread's stack for one after a stack overflow;
2. asks for the 1 ms timer even with the window hidden, and for no window when a drive is not ready;
3. has the C library make the arguments and the environment, handles the text window's events and checks for a
   player's start;
4. if it is to run the game itself, reads the settings and reserves the [fixed addresses](memory.md#the-fixed-places),
   starting a new process if necessary;
5. runs the constructors, by their priorities, calls `main`, and `exit` with its result.

- **The manifest** is in the start's own assembler lines (`start_image.h`), so no resource compiler is needed: UTF-8
  for the plain calls, long paths, and the caller's rights. `lld-link` takes the resources of one object, so the
  details of a build with a name are there too, and an icon would have to be.
- **A player's start** goes to `launch_windows.c` as soon as the arguments are there ([Started by a
  player](#started-by-a-player)).
- **`exit` and `on_exit`.** `start_exit.h` defines both: Windows's C libraries have no `on_exit`, and
  `port/link/start.cpp` ends a run with it. Nothing may import the DLL's `exit`. One thread ends
  the program; another that calls `exit` waits, and the graphics backend ends before the exit-time functions.
- **The link:** `port/probe.py`'s `WINDOWS_LINK_FLAGS`, the port's objects first (with `start_msvcrt.c` or
  `start_ucrtbase.c`, by the C library), then the C library's import library, then the system libraries in
  `WINDOWS_DECORATED_LIBRARIES` in `port/probe.py`.

### Started by a player

`launch_windows.c` takes over when a player starts the program: with a double click, by its name in a player's folder,
or through `play.cmd`, which says so in `HALO2_PORT_START_FILE`. Every tool here sets `HALO2_PORT_WINDOW` or gives the
program no text window of its own, and starts the game itself.

The launcher stays in the text window. It starts a second process to find and check the player's copy and print
the folder's name. If the check succeeds, it starts the game with that folder. If Windows or the graphics driver
ends the game, the launcher can still read the log and say what happened.

The launcher returns 0 on success, 1 after reporting an error, or 2 if `play.cmd` belongs to another build.
`play.cmd` reports that last error and can also say when Windows did not let the launcher start. The launcher also

- takes a copy that is dropped on the program (`play.cmd` hands on the whole line it was started with, since the command
  interpreter breaks a name with `&` in it), opens the window, and chooses its size, the graphics card, the sound and,
  with a folder `drives` beside the program, the place of the saves, these all behind the player's settings file;
- keeps `log.txt`, the last game's `log-before.txt`, `output.txt` and `window.txt` beside the program. It holds the log
  open, so a second start from the folder finds the first one and ends.

**The text window** goes away with the game after a double click, unless something went wrong or could be better: a
damaged file, a full or missing disk, no memory addresses left, the processor in the graphics card's place, no sound, no
music, a map pack with a fault, a line or a key in the settings file that is of no use, a settings file beside the
program, where the game does not read it. Then it says so and stays until Enter is pressed; `play.cmd` keeps it each
time. The program is linked as one for a text window, since the copy's progress is read there too, Ctrl+C ends a game
whose window never came, and the tests, a launcher and the command interpreter wait for its end.

## The update file

`windows/update.cmd` is one text file that a player starts to get the newest build. The game never starts it, and it leaves
nothing behind that runs later. It needs Windows 10 from version 1803 on, which brings `curl`, `tar` and `certutil`.

- **What is newest.** It reads this repository's releases from GitHub's API and takes the last tag, by name, that begins
  with `port-test-windows-` and has a ZIP file. The build in the folder is the release whose `target_commitish` is the
  commit in `version.txt`. So a release needs such a tag, its full commit as the target, and a ZIP file with one folder
  that has no folders in it.
- **What it trusts.** The ZIP file must have the size and the SHA-256 that the API states. When the API states none for the
  newest build, nothing is fetched, and no older build is taken in its place.
- **The exchange.** The new files are unpacked in `halo2-port-update`, on the same disk, so putting them in place only
  renames them. `halo2-port.exe` leaves first and comes last: no game starts from half an update. A start of `update.cmd`
  that finds the old program there and none in the game's folder puts the old files back. It does not ask before that, only
  before it fetches a build.
- **Itself.** Windows reads a batch file while it runs, so `update.cmd` is replaced last, in a block that ends the run.
- **Under RecompLauncher** (`RECOMPLAUNCHER` is set) it only says that the launcher does the updates. Started by hand in
  the launcher's folder it cannot know that. Where a folder `game` with `maps` lies beside it, it says to answer no.

`python3 port/link/player_folder_test.py update` runs it under Wine with stand-ins for `curl`, `tar` and `certutil`.

## The host layer for the port's other folders

Host code for graphics, sound, the window and the network is written against C and POSIX names. `windows/` has one small
header for each such header they include, and each includes `host_windows.h`. A Windows build adds
`-Iport/runtime/windows`, compiles the file as it is and links it with the host layer's three files
(`WINDOWS_HOST_LAYER` in `test.py`). It gives them:

- files and folders, with `rename` over an existing file, reads and writes at an offset, and times to 100 ns;
- threads, mutexes, conditions, sleeps on the steady clock, a thread's processor time, and the number of processors
  (`sysconf`);
- prints to any stream (`snprintf` by C99's rule), the float forms of the maths calls, and the ones that `msvcrt.dll`
  lacks (`log2`, `exp2`, `lrint` and their like);
- `setenv` and `unsetenv` over the C library's own call. Windows keeps no variable without a value, so an empty value
  takes the variable away;
- `dlopen`, `dlsym`, `dlclose` over the system's loader. The function pointer you give the result of `dlsym`
  must use the library's calling convention, usually `__stdcall` for Windows system calls.
  The host layer has no `dlerror`, no `openat`, no call to start a process and no `mmap` (use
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
| a sleep or a timed wait may end one tick early | a sleep and a wait for a lock go on to their end; a wait on a condition does not say that its time is over |
| an empty drive's top folder lists nothing | it is an empty folder |
| a disk that fills up may take a part of a write, which under Wine the C library calls a failure, for an older call's reason | the part counts as written, and the next write fails for want of room |
| the C library may end the program for an `fopen` mode it does not know | the mode is read here; an unknown one fails |

The game needs [64-bit Windows](memory.md#the-fixed-places). For file names with letters outside the system's
code page it needs Windows 10 version 1903 or later, which honours the manifest's request for UTF-8.
