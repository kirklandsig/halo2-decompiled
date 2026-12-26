# More on the runtime's tests

They need Python 3 and clang and run from the repository's root; the Windows forms also need `lld-link` and Wine. Run
`pc_check_test.py` with no other Wine program beside it: three of its cases need the game's own network ports, and it
waits ten minutes for them. Beside other copies of the game it needs a Wine folder (`WINEPREFIX`) and a network of its
own: `unshare --map-current-user --net --keep-caps`, a dummy card with an address and a default route, and then
`setpriv` to give up all rights, as some cases need a folder that may not be written to.

`test.py`:

1. builds the runtime as `port/link.py` does. Linux needs `-mstackrealign` because the game
   aligns the stack to 4 bytes and host code can expect 16. See [The compiler](../../compat/docs/compiler.md).
2. checks each exported `_Name@N` against the source and the game's object references.
3. builds each family's test (`*_test.cpp`) the way a game object is built, links it with the runtime and runs it with
   a fresh folder of its own under `build/port/runtime/root/`, eight families at a time;
4. counts, for each call, the checks that pass (`build/port/runtime/summary.txt`). A run that ends with the wrong
   status, or before its last line, fails.

`settings_test.py` checks settings throughout `port/` against the table and folder READMEs. Names beginning with
`HALO2_PORT_TEST_` are exempt. The words by which the port's other programs know a line of the game's log
(`windows/log_words.h`, `linux/check-pc.sh`) are held against the sources.

**No test writes into a folder of the user's.** `test.py` starts each test with none of the port's settings and none
of the variables that name the user's own folders. The first call of every test (`test_root.h`) ends it with status 9
where the root, or a drive that a setting maps, is not the test's own. To start a test by hand, put a file named `a
test may write here.txt` into its root.

**Game code in the tests.** The file, input (with a stand-in pad) and async tests link the game's own layers.

Beside `test.py`, `windows_tests.py` and `windows_start_tests.py` have the runs under Wine, `output_checks.py` the tests
that start several times, `player_checks.py` the ways a desktop starts the program, and `test_tools.py` what they share.

The Linux tests also run as Windows programs, but for the ones that need a Linux event device or a Linux desktop. Tests
tell the systems apart by `__ELF__`: the game's msvc-elf target defines `_WIN32` on Linux too. A new check should be
seen to fail, with the fault put back in a scratch copy.

**Under Wine** tests disable pads with `HALO2_PORT_GAMEPADS=0` except when testing them. Output goes to files because
background services can keep a pipe open. Ending while a thread starts or stops can lose the exit status. Tests never
stop a Wine process.

`windows/run_program.py` starts one of the port's Windows programs under Wine with a time limit that reaches it. At
the limit it asks the window to close, then sends Ctrl+C, and it names what still runs; it kills nothing. The program
is looked for in the folder it is to run in, too:

    python3 port/runtime/windows/run_program.py --seconds 300 --out DIR --folder DIR -- play.cmd
