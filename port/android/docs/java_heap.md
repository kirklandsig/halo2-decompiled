# The Java heap and the game's memory

This page is for reading a report when the game does not start and for work on [the loan](../app/heap_loan.c).
The game's files hold pointers into memory, so the game needs two fixed address ranges
([`app_space.h`](../../compat/not_x86/app_space.h)). The end addresses below are excluded.

- `0x80060000` to `0x84000000` holds the game's physical memory and the first view of graphics memory.
- `0xf3144000` to `0xf4000000` holds the second view of graphics memory.

Android's Java runtime (ART) reserves its heap below 4 GB before the app starts. Where the heap covers either
range, the game may be able to borrow the unused pages until it stops.

## Where the heap lies

Look for the two `port app: fixed place` lines in the report. Each gives a start address and a byte count in hex,
separated by `+`, then the result of the check. The app lists up to three occupants when it checks the map.
Without a map it says `unknown` unless the range is still on loan.
`free` means nothing occupied it. `left to the game's library` means the library still has to check the loan.

The main space holds the app's Java objects. At phone startup the copying collector reserves twice the largest heap
the phone allows any app. It usually asks for `0x12c00000` (Android 15: `0x14000000`, Android 16: `0x02000000`). If
the nonmoving space starts there, the request starts at its end. If the space does not fit, ART looks for a gap. An
app with a smaller limit keeps only the beginning of that space. Where the space fits depends on the position of the
boot image, the `boot.art` files of Android's own framework near `0x70000000`. Two examples:

- **512 MB or less.** The main space can fit below the boot image. The space for large objects can then lie above
  the boot image and cover the game's first range. The [game's library](../../compat/not_x86/docs/app_library.md)
  can borrow from this space for the first range only.
- **768 MB.** In the [layout used by the tests](../app/test/reported_phone.h), the 1.5 GB reservation does not fit
  below the boot image. The main space lies above it and the large objects near the bottom of memory.
  An app with a limit of 256 MB keeps 512 MB of main space starting at `0x77a00000`. This covers the game's first range.

The search for a gap begins at a random address, so a restart of the phone can change the picture, but seldom does.

## Which part may lend

The game needs a part whose far end the runtime leaves alone. The names are those in `/proc/self/maps`, without
`dalvik-`. "The runtime's file" is in [ART's public source](https://android.googlesource.com/platform/art/), below
`runtime/gc`.

| Part | Android | May it lend? | What the runtime does with the free pages | The runtime's file |
| --- | --- | --- | --- | --- |
| `main space (region space)`, the copying collector's | 11 to 16 | **Yes**, far from its start | It takes the lowest free region of 256 KB first, also for copies and large objects. From Android 15 on a collection can drop the pages of all free regions. | `space/region_space.cc`, `region_space-inl.h` |
| the same | 9, 10 | No | It closes the free regions and opens them one by one. The app needs Android 11. | `space/region_space.cc` |
| the same, in a runtime made for finding faults | all | No | It closes the free regions and uses the whole space in turn. | `space/region_space.h` |
| `main space`, the collector's that works with page faults | 14 to 16, and older ones with an updated runtime | No | Each collection moves the whole space to another address in one call, which fails or takes the game's pages along. | `collector/mark_compact.cc` |
| `main space`, `main space 1`, older collectors' | 8 to 16 | No | The free end is closed and opens as the heap grows. A trim or a change of collector drops or swaps whole spaces. | `space/malloc_space.cc`, `heap.cc` |
| `free list large object space` | 8 to 16 | Yes, by the game's library | It fills from the start, and only the pages of a freed object are dropped. | `space/large_object_space.cc` |
| `zygote space`, `non moving space` | 8 to 16 | No | In the test layout the zygote space takes 64 MB. These spaces hold objects that never move. | `heap.cc` |
| bitmaps, card tables, mark stacks | 8 to 16 | No | The runtime asks for them without a limit of 4 GB. | `accounting/` |
| compiled code, app images, files | 8 to 16 | No | All of it can be in use at any time. | `runtime/jit` |

## How the loan works

Right before the game starts, `bridge.c` asks `heap_loan.c` to check each fixed range separately.
The following checks and safeguards apply to a loan from the main space.

1. A single main space named `main space (region space)` covers all or part of the range. No other mapping
   overlaps the range. The pages to borrow must be private, readable and writable, with no right to run code
   (`rw-p`). The app borrows just the overlap.
2. The space begins at least 96 MB before the loan. The game's process has a few megabytes of Java objects, and the
   runtime lets such a heap grow to some 20 to 40 MB before it collects.
3. No page of the loan or of the 32 MB before it is in memory. A page that was used earlier and then dropped does not
   count. If the system does not say, there is no loan.

The app closes the last 16 MB before the loan to all access, then unmaps the pages to borrow so the game's library
finds the addresses free. If either operation fails, the report says `not lent, the system refused`.
When the game has stopped or could not start, the app tries to give the addresses back:

1. It puts empty pages there. If something else has taken the addresses by then, or the system refuses the pages, the
   loan stays open and the other steps are left out: the closed part before the loan stays closed, and the next report
   says `still lent to the game`.
2. It asks the system to restore the pages' old name and reopen the 16 MB before them.
   The app counts the loan as returned even if either request fails.

After a failure to stop the game nothing is given back, since a part of the game may still use its memory.

Three things keep a run from being damaged without a word:

- **The game's memory is a file in memory** (`port/runtime/memory_linux.h`). When the runtime drops the pages of its free
  regions, private pages would come back empty. Those of a file keep their contents.
- **The last 16 MB before the loan are closed.** An object there ends the process at once, before one could reach the
  game.
- **The 16 MB before the closed pages have to stay empty.** During play `Play.java` checks them about every 50 ms.
  If a page is in memory or the system cannot tell, the app calls `stop` without first asking the game to save
  a checkpoint. If the stop succeeds, the app tells the player why the game ended. Play resumes from the last save.
  The size of the heap that Java reports would not do: for the first two seconds of a process it is the largest one
  allowed.

## Other ways, and what they cost

- **A process without a Java heap.** An app may start a program of its own, which has the low addresses to itself. It
  gets no window, no gamepads and no sound focus from Android, so all of these would have to go through a second
  process, and Android may end such a program at any time.
- **Another place or size for the heap.** Android sets both when the phone starts, for all apps. The one file with
  which an app can change them works only in an app that is open to a debugger, and with it the player's saves.
- **A second start.** Every process of an app is a copy of one that the phone made at its start, with the same places.

## What the tests show

[Checks without a phone](../README.md#checks-without-a-phone) gives the commands.
`app/test/run.sh` checks which mappings the app accepts, refuses or leaves to the library. One test uses a layout
based on a phone report. The report ended at `0x7150f000`, so the test estimates where the zygote and main spaces lie.

Under `qemu-aarch64`, `test.py` starts the Linux game library on borrowed pages while the stand-in heap drops
the pages of all its free regions about every 10 ms. Only a phone tests the loan with Android's own Java runtime.
