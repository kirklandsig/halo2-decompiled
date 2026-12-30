# How to measure

How to find out where the time of a frame goes, whether a small PC keeps up, and
which of two ways of drawing is the faster one: the three tools of `port/speed/`,
`run.py`, `small_pc.py` and `compare_forms.py`.

They need Python 3, clang, nm and addr2line. The folder with your copy's `maps`
is `HALO2_PORT_DRIVE_D` (or `--data`) and is only read; the campaign also needs
`HALO2_PORT_XBE`, your copy's executable. No other setting of yours reaches a
program that was built before and is only run again (`--image`): give it by
`--env`.

Two words used below. The *blank* is the display's refresh, 60 times a second; the
game waits for every second one, which makes its 30 frames a second. A *form* is
one of several ways to do the same drawing, chosen by a setting ([what each
is](how_a_frame_is_drawn.md)).

## One run

    python3 port/speed/run.py --script title --seconds 150 --graphics software --name title-sw
    python3 port/speed/run.py --script campaign --seconds 420 --graphics software --name camp

This builds the port (under the tag `speed-NAME`, or `--tag`; a new tag
compiles every file, so keep a few and use them again), plays a gamepad
script through `port/play/run.py` with the sampler loaded, and writes
`build/speed/NAME/table.md`. `--env`, `--define` and `--link-arg` reach the
run and the build as they are. The run keeps its program beside its samples,
and that image can be run again without a build:

    python3 port/speed/run.py --name again --image build/speed/camp/image-run.elf --script campaign --graphics software

`--graphics quiet` draws the Vulkan path on a device that answers every call
at once and draws nothing (`host/quiet_card.c`), so what is left is the main
thread's own work. Its wait for the blank (`main_time_wait_for_vblank`) sleeps and
takes next to no processor time. As on most players' cards, a pass cannot read its own
colors in the order the pixels are drawn (*ordered attachment reads*); `QUIET_ORDER=1`
gives the device these reads. `--game-opt` is how far the game's own files are optimized, 2 unless
told otherwise, as in a player's build; without it the main thread takes half
as long again.

Other tables from a run already made:

| Option with `--analyze NAME` | What it writes |
| --- | --- |
| (none) | the whole table again |
| `--span 420-540` | the tables of that part of the run, in seconds. The host's count for each thread, the drawing's checks and the draws by shape stay those of the whole run |
| `--every 10` | frames a second for every 10 s (30 by default) |
| `--slowest 10` | the ten slowest stretches of 10 s (`--every` sets the length), each with its frames and the functions its time went into |
| `--scene 721` | the frames with about 721 draws each, wherever they are in the run |
| `--lines [FUNCTION ...]` | the samples by source line, inlined helpers on their own lines |
| `--lines --thread main` | one thread alone, by owner, function and line |

`--compare A B` puts runs side by side, window by window, with `--span` or
`--scene` for a part of them. `--census` has the queue count every draw
under its shape (its target, program, textures, filters, tests and blend) with
its pixels and processor time. `--notes` keeps the device's counts for each
frame; the frame's picture is deleted, as nothing of a player's data is kept.

## On a small PC

`small_pc.py` asks one question: are there 30 frames a second on a PC with few
processors? It holds a kept program, Linux's or Windows's (a name in `.exe`,
which Wine runs), to the processors least at work, all beside one memory, and
has the graphics device write down every frame's time by parts:

    python3 port/speed/small_pc.py --image IMAGE --processors 4 --script campaign --seconds 300 --name four --by 20
    python3 port/speed/small_pc.py --image IMAGE.exe --processors 2 --graphics quiet --script campaign --name two --by 20
    python3 port/speed/small_pc.py --analyze four --window opening:100-150 --window steady:697

For each part of the run the table has the frames a second, the *late* frames
(those that came a blank or more late, past 41.7 ms), the frame's work without
its waits for the blank, the longest parts of it, and what other programs took
of the same processors. `--window NAME:697` takes the frames with about 697
draws. A run that lost a third of its processors to other programs says little
about a PC of its own: compare runs begun together, and read the times file's
`cpu` column where the build has one, the main thread's own processor time.
`--quiet 0.6` keeps only the seconds in which the others took at most 0.6 of one
processor, summed over the held ones, the nearest a shared machine comes to such a PC. Two runs
begun together get different processors while the host has enough for both.

Writing those times costs time itself, on Windows most (a look at the clock is a
call of the system there). `--plain` asks the device for nothing and counts the
frames in the program's memory instead (a Windows program needs its link map,
`--map`): fewer columns, and the table to trust for Windows.

## A walk through the levels

The script's presses stop in the first level's steady scene. For the rest of
the campaign let the port's scripted player walk: `--play-option` hands a word
on to `port/play/run.py`, and `--slowest` then finds the places a player
feels, which the mean hides.

    python3 port/speed/run.py --script tutorial --seconds 1600 --graphics software \
        --name walk --play-option=--drive --play-option=--difficulty --play-option=easy
    python3 port/speed/run.py --analyze walk --slowest 10

The player's way and pace depend on the frames it gets, so two walks are never
the same frames: compare forms with `compare_forms.py`, and use a walk to find where
the time goes.

## Two forms of the drawing

**Compare only what ran at the same moment.** The same work can take half as
much processor time again when other programs share the processors' caches and
memory, so a number from this morning and one from tonight say nothing about
each other. `compare_forms.py` compares forms under the same load and gives each
difference its standard error. `--form NAME:VARIABLE=VALUE` names a form and the
variable that makes it; a name with nothing after the colon is the program as it is:

    python3 port/speed/compare_forms.py --image IMAGE --script campaign --scene 721 --turns 14 \
        --form every: --form rows:port_raster_half_value=1 --form both:port_raster_half_value=2

runs one game and changes the settings in its memory every few seconds. Each
round has every form once, and a form is compared with the first one of its own
round. This is for a scene that stands still.

    python3 port/speed/compare_forms.py --beside --image NEW --script campaign --from 40 --turns 40 \
        --form start@OLD: --form end: --window "choose profile:35-54"

runs one game a form at the same time and compares the same seconds. This is
for scenes that move, such as the one behind the menus' panels. A pair of runs
has a bias of its own of a few percent (on a PC with several processors it
matters which one's memory a run lands in), so **make every pair twice, with each form
first**, and believe what both say.

A setting's variable is its name in the code, such as `port_raster_half_value`
or `port_raster_join_value`; `--cpus 4` holds the runs to four processors,
`--main` counts the main thread's work alone, and `--graphics quiet` takes the
Vulkan path (as `run.py`'s). The wait for the blank sleeps
(`port/graphics/blank_wait.cpp`), so a frame that is ready early does not show the
wait as work.

## Rules worth keeping

- The number to improve is the **work a frame**. Frames a second also depend
  on how many processors the host had free, so write the load beside them.
- A small loop over the stage shows what a change can give; only the game
  shows what it does give, and that is usually less, since a frame has
  everything else in it too.
- A run with a frame file, notes or a check is slower than a player's.
- Give the machine at least a minute in the scene. The menus begin about 8 s
  into a run and the first level's steady scene after about 200 s.

## What the tables show

- **Frames a second at each screen**, from one press of the script to the next,
  with the main thread's busy share and the host graphics device's; and **by
  time**, for parts the presses do not mark.
- **Processor time by thread, stage and function.** A stage is the source file
  a function comes from, or the library, or the kernel. The color programs'
  machine code is a stage of its own.
- **Threads busy.** For each group of threads: how many were at work, how many
  processors they took, and how long a thread that was ready to run had none.
  Threads that are seldom busy and seldom wait are short of work: some step no
  one can share is holding them up. Threads that wait are short of processors.
- **The drawing's checks**: what each check that was on counted last, and what
  it found to differ.
- **The queue's notes** (`--env HALO2_PORT_RASTER_QUEUE=notes`): every count the
  queue keeps, by its name: draws queued, joined and set up ahead, what the
  bands and the threads did, what the game's thread waited for and how long,
  triangles never put together, levels kept worked out. With `--span`, what was
  added in that part of the run.
- **Draws by shape** (`--census`), the costliest first, and grouped by the
  length of the program and by whether the triangles are seen in depth.

## How the sampler works

`host/sampler.c` is a small library loaded into the run from outside; nothing
of it is linked into the port. Each thread gets a timer on its own processor
time. A tick writes down the thread, the time and the address it was at, and a
thread of the sampler's puts these into a file every 20 ms, with every thread's
processor time and its time without a processor every 2 s. `run.py` then turns
addresses into functions and lines.

- The timers are per thread because the host graphics device's threads block
  every signal, and a timer for the whole process would give their ticks to
  some thread asleep.
- The link keeps a program's source lines in a file beside it
  (`image-run.elf.debug`): copy the two together, as the tools do.
- A library names only the functions others may call. Its other code shows as
  `(no name in libc.so.6)`: for the C library that is nearly always a copy, a
  fill or a comparison of memory.
