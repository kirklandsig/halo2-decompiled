# On Windows

How the Windows program starts, how it keeps the game's calls apart from Windows's, how a player's folder gets a
newer build, and how the same host code can run on Linux and Windows.

## On Windows: the runtime's own names

Some runtime and network calls share names with Windows libraries but do different things.
For instance, Windows would look for `d:\` on a real drive. Three rules give the game the port's calls.

1. **Link order.** The port's objects go on the link line as objects, before any import library. A linker takes an
   import library's member only for a name still undefined.
2. **Nothing imports a namesake.** An object that imports one (`__imp__Sleep@4`) makes `lld-link` stop with "duplicate
   symbol", so a wrong binding cannot pass silently. Host code reaches the system through other names only: Windows
   calls the game does not use, the wide forms for files, or `GetProcAddress`.
3. **The platform headers never mark these calls `dllimport`.**

On Linux install the [Windows build tools](../../docs/building.md#the-tools). From the repository's root run
`python3 port/runtime/test.py --windows`. It makes import libraries from DLL export lists. Look for
equal counts before `namesakes defined by the port's objects`, `imported: none` and a line saying that an object importing
`Sleep` stops the link. `built, not run` is expected here. Add `--wine` to [run the tests](tests.md).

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
  icon ([app_icon.py](../../link/app_icon.py)) and the details of a build with a name are there too, in all three programs.
- **A player's start** goes to `launch_windows.c` as soon as the arguments are there ([Started by a
  player](#started-by-a-player)).
- **`exit` and `on_exit`.** `start_exit.h` defines both: Windows's C libraries have no `on_exit`, and
  `port/link/start.cpp` uses `on_exit` to register `port_link_end`. It ends the process before the game's
  static destructors run. Nothing may import the DLL's `exit`. One thread ends
  the program; another that calls `exit` waits, and the graphics backend ends before the exit-time functions.
- **The link:** `port/probe.py`'s `WINDOWS_LINK_FLAGS`, the port's objects first (with `start_msvcrt.c` or
  `start_ucrtbase.c`, by the C library), then the C library's import library, then the system libraries in
  `WINDOWS_DECORATED_LIBRARIES` in `port/probe.py`.

### Started by a player

`play.cmd` sets `HALO2_PORT_START_FILE` to tell `launch_windows.c` to take over. For a direct start,
`is_for_a_player` checks that the program's name begins with `halo2-port` or `image-`, ignoring case, and
that `HALO2_PORT_WINDOW` has no value. It also needs one of the following:

- The program has a text window to itself, as after a double click.
- `play.cmd` is beside the program and neither `HALO2_PORT_DRIVE_D` nor `HALO2_PORT_ROOT` has a value.

Otherwise the program goes on without the launcher.

The launcher stays in the text window. It starts a second process to find and check the player's folder or disc
image. If some files are missing, Enter can still start the game. A missing copy or an interrupted disc copy stops
the launch. The launcher starts the game in a new process. If Windows or the graphics driver ends the game,
the launcher can still read the log and say what happened.

The launcher returns 0 on success, 1 after reporting an error, or 2 if `play.cmd` belongs to another build.
`play.cmd` reports that last error and can also say when Windows did not let the launcher start. The launcher also

- takes a folder or disc image dropped on the program. `play.cmd` passes the dropped name in `HALO2_PORT_DROPPED`
  because the command interpreter can split a name at `&`. The dropped name replaces `HALO2_PORT_DRIVE_D`
  in the environment before the launcher reads `settings.txt`.
- opens a window by default. See [the save root](../../docs/saves.md#where-the-saves-are) and [setting precedence](../../docs/settings.md#how-a-setting-is-read).
- keeps `output.txt` and `window.txt` beside [the logs](../../link/docs/player_folder.md#after-a-game).
  It holds the log open, so a second start from the folder finds the first one and ends.

**The text window** goes away with the game after a double click, unless something went wrong or could be better: a
damaged file, a full or missing disk, no memory addresses left, the processor in the graphics card's place, no sound, no
music, a map pack with a fault, a line or a key in the settings file that is of no use, a settings file beside the
program, where the game does not read it. Then it says so and stays until Enter is pressed. `play.cmd` waits for
a key after every run unless `RECOMPLAUNCHER` is set.
The program is linked as one for a text window, since the copy's progress is read there too, Ctrl+C ends a game
whose window never came, and the tests, a launcher and the command interpreter wait for its end.

## The update file

`windows/update.cmd` is one text file that a player starts to get the newest build. The game never starts it, and it leaves
nothing behind that runs later. The settings window has a button that starts it and closes the window, whose own
file may be replaced too. It needs Windows 10 from version 1803 on, which brings `curl`, `findstr`, `tar`
and `certutil`.

- **What is newest.** It reads the first page of up to 100 releases from GitHub's API and takes the last tag
  by name among ZIP download links matching `/port-test-windows-.*\.zip`. To identify the installed build it compares
  the first ten characters of `target_commitish` with those of `Source` in `version.txt`. If several tags match,
  it takes the last by name. Give a release its full commit as the target and a ZIP file with one folder that
  has no folders in it.
- **What it trusts.** The ZIP file must have the size and the SHA-256 that the API states. When the API states none for the
  newest build, nothing is fetched, and no older build is taken in its place.
- **The exchange.** The new files are unpacked in `halo2-port-update`, on the same disk, so putting them in place only
  renames them. `halo2-port.exe` leaves first and returns last among the game files. A start of
  `update.cmd` that finds the old program there and none in the game's folder puts the old files back. It does not ask
  before that, only before it fetches a build.
- **Itself.** Windows reads a batch file while it runs, so `update.cmd` is replaced last, in a block that ends the run.
- **Under RecompLauncher** (`RECOMPLAUNCHER` is set) it only says that the launcher does the updates. Started by hand in
  the launcher's folder it cannot know that. Where a folder `game` with `maps` lies beside it, it says to answer no.

From the repository's root run `python3 port/link/player_folder_test.py update`. It uses Wine and stand-ins
for `curl`, `tar` and `certutil`. Look for `0 failed` and check that the line does not say `its starts skipped`.

## The host layer for the port's other folders

Host code for graphics, sound, the window and the network is written against C and POSIX names. `windows/` has one small
header for each such header they include, and each includes `host_windows.h`. A Windows build adds
`-Iport/runtime/windows`, compiles the file as it is and links it with the host layer's files
(`WINDOWS_HOST_LAYER` in `test.py`). It gives them:

- files and folders, with `rename` over an existing file, reads and writes at an offset, and times to 100 ns;
- threads, mutexes, conditions, sleeps on the steady clock, a thread's processor time, and the number of processors
  (`sysconf`);
- prints to any stream (`snprintf` by C99's rule), the float forms of the math calls, and the ones that `msvcrt.dll`
  lacks (`log2`, `exp2`, `lrint` and their like);
- `setenv` and `unsetenv` through the C library's `_putenv`. An empty value removes the variable.
- `dlopen`, `dlsym`, `dlclose` over the system's loader. The function pointer you give the result of `dlsym`
  must use the library's calling convention, usually `__stdcall` for Windows system calls.
  The host layer has no `dlerror`, no `openat`, no call to start a process and no `mmap` (use
  `host_memory.h`).

### What a Windows PC does and Wine does not show

The host layer, the start-up and `memory.c` follow what Windows documents. `windows/strict_system.c` plays such a
Windows in the host layer's test:

| On a Windows PC | What the port does |
| --- | --- |
| a folder's name may have letters the system's code page lacks | names go to the system in its own 16-bit form, and the manifest asks for UTF-8 |
| plain paths fail at 260 characters, or 248 when making a folder | the port switches to the longer form (`\\?\`) at 240 characters for full drive and network paths |
| `aux`, `nul`, `com1` name devices; a dot or space at a name's end is dropped | the same full paths take the longer form for these names too |
| the C library's open blocks deletion and replacement | the runtime allows both. A rename tries POSIX, then a plain move, then moving the old file aside if access was denied |
| a deleted file still open elsewhere may keep its name | ordinary lookups see a missing file. A call that needs the name for a new file tries again |
| a scanner or a backup holds a new file for a moment | up to four retries, with waits of 1, 10, 20 and 40 ms. A rename and putting the old file back each get their own retries |
| the older delete call refuses a read-only file | the port tries POSIX deletion first and clears the mark for the older call |
| the C library has room for so many open files | an open that finds none changes nothing on the disk |
| a sleep or a timed wait may end one tick early | a sleep and a wait for a lock go on to their end; a wait on a condition does not say that its time is over |
| an empty drive's top folder lists nothing | it is an empty folder |
| a full disk may take only part of a write. Under Wine the C library can report an earlier call's error instead | the port counts the bytes written. The next write reports that the disk is full |
| the C library may end the program for an `fopen` mode it does not know | the mode is read here; an unknown one fails |

The game needs [64-bit Windows](memory.md#the-fixed-places). For file names with letters outside the system's
code page it needs Windows 10 version 1903 or later, which honors the manifest's request for UTF-8.
