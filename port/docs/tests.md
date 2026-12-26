# The tests

Each folder has its own. None opens a window on the display, and none needs the game's files. They
can run side by side, but for the window's with `--wine` and the PC check's, which want no other
Wine program beside them. No test makes a Wine folder, brings one up to date or stops a Wine process.

| Command, from the checkout's root | What it tests |
| --- | --- |
| `python3 port/probe.py` | which game files each compiler reads |
| `python3 port/compat/msvc_runtime_test.py` | the compiler layer's runtime: the C library as the game meets it, `new` and `delete`, the reports, 40,000 random numbers printed; `--target msvc --wine` as Windows programs |
| `python3 port/runtime/settings_test.py` | that each setting the code reads is in [Settings](settings.md) and each one there is read, that the player's file has no other than a PC needs, and that the scripts and the Python programs read it alike |
| `python3 port/compat/float_unit_test.py` | 159 patterns with and without SSE, 20,000 inputs, the cases the compiler step must leave alone, and its list of functions |
| `python3 port/compat/start_order_test.py --tag TAG` | whether the order of the files' start-up code can matter: a linked Linux program is started with its own order, the other way round and mixed, stopped where `main` begins, and its variables are compared |
| `python3 port/runtime/test.py` | the runtime on Linux, and the settings; with `--windows --wine` as Windows programs, and `--windows-library ucrtbase` with Windows's other C library |
| `python3 port/runtime/linux/test.py` | `check-pc.sh`, `play.sh` and `make-report.sh` on made-up PCs |
| `python3 port/runtime/pc_check_test.py` | `check-pc.exe` and `make-report.cmd`, under Wine, with faults put in |
| `python3 port/compat/console_results_test.py` | 73 places where the game's source could give another result here than on the console, each from the game's own file; names after it (`tree_cells`, `'direction*'`) run those alone |
| `python3 port/compat/console_code_test.py --tag TAG` | a linked game's functions beside those of the console's program, `build/halo2.exe`, on the same made-up inputs, to the last digit; `port/compat/console_code_runner_test.py` tests the comparison itself |
| `python3 port/compat/two_forms_test.py` | the functions with a part of their own for the port: that it gives the console's numbers, and is needed |
| `python3 port/compat/same_code.py COMMIT` | no test, a comparison for a clean-up of the game's source: whether every function still makes the same code for the port as COMMIT's source does |
| `python3 port/compat/evaluation_order_test.py` | that no result of the game's source depends on which part of an expression is worked out first, which C++ leaves to the compiler |
| `python3 port/compat/assembly_carry_test.py` | that a register one of the game's assembly blocks sets reaches the next block, which clang does not promise; run it with a new compiler |
| `python3 port/compat/campaign_players_test.py` | the campaign for three or four on one screen, on a made-up game: how many players its options may have, beside whom one begins, who goes with whom where a level's script moves two, who rides and who waits where it has machines for two, who counts as fallen, what becomes of a unit that is kept back, and what the computer's soldiers know of each; and that without the setting nothing changes |
| `python3 port/compat/reciprocal_test.py`, `port/compat/replaced_names_test.py` | the tables of approximate reciprocals, against the processor's own, and the routines the game's assembly blocks call; that the port's function is kept where the game has a body of the same name. `reciprocal_test.py --windows` runs the routines as Windows programs under Wine |
| `python3 port/compat/x86_in_c_test.py` | that what stands in for x86 on ARM ([Another processor: ARM](../compat/docs/arm.md)) answers like the game's `__asm` blocks and the PC's vector instructions, bit for bit, for a million inputs each; `--every` takes all 2^32 floats where a body has one input; `--arm` runs what stands in on ARM too, in an emulator |
| `python3 port/compat/not_x86/same_answers.py`, `arm64_test.py` there | that 13,029 of the game's functions, called one by one with made-up values, answer on both kinds of ARM (in an emulator) as on a PC; that the game's 64-bit code and ordinary C understand each other's calls |
| `python3 port/platform/test.py` | the sizes of the platform layer's records |
| `python3 port/graphics/test.py` | the graphics device, both ways |
| `python3 port/sound/test.py` | the sound device and the outputs |
| `python3 port/library/test.py`, `port/link/library_windows_test.py` | the other library calls, on Linux and as Windows programs |
| `python3 port/online/build_test.py` | the network and the headset; `--native`, `--windows --wine` |
| `python3 port/window/test.py` | the window; with `--wine` Windows's too |
| `python3 port/link/link_test.py`, `whole_test.py`, `two_programs_test.py` there | the link; that no function the game comes to is missing; after a link of both, that the Linux and the Windows program ask the same functions for each source line |
| `python3 port/link/first_start_test.py`, `port/link/player_folder_test.py` | choosing a copy of the game and testing both player folders, including simulated Linux PCs |
| `port/play/test.py`, `port/winplay/test.py`, `port/menus/test.py`, `port/speed/test.py` | the programs that play |
| `port/longrun/test.py`, `port/longrun/evening_test.py` | counters that come round; the made-up player that plays an evening, closes the window and presses every key |
| `python3 port/checks/test.py` | the checkers' marks on the game's pools, page caches, heaps and level data, their reports, the table of values at odd addresses and the list of known places, the comparison of two builds, and each fault mended |

`port/menus/run.py` plays the menus on your own copy. Its status 1: a way did not go as its script says.

**Values that nobody has set.** A variable or a block of memory that was never written often holds 0, and a mistake
stays hidden until it holds something else. [Garbage in all of them](../compat/README.md#the-tests) finds such places.
