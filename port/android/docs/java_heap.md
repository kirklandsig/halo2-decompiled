# The Java heap and the game's memory

The game's memory has to stand at fixed addresses, 0x80060000 to 0x84000000 and 0xf3144000 to 0xf4000000, since the
game's files hold pointers into it. Android's Java runtime (ART) reserves its heap below 4 GB too, in every app's process
and before the app's first line runs. An app cannot move or shrink it. This page says how the two share the addresses:
for work on [the loan](../app/heap_loan.c), and for reading a report of a phone where the game does not start.

## Where the heap lies

The runtime reserves twice the largest heap for its main space, which holds the app's Java objects. It asks for the place at 0x12c00000 (Android 15:
0x14000000, Android 16: 0x02000000), and takes the first gap that is wide enough when that one is not. The boot image,
the `boot.art` files of Android's own framework, lies near 0x70000000.

What counts is the largest heap that the phone allows any app: the runtime reserves for that as the phone starts. An app
with a smaller limit then keeps only the beginning of the space. Two examples:

- **A phone whose largest heap is 512 MB or less** has room for it in front of the boot image. The space for large objects then comes behind
  it, over the game's memory. The game's library [borrows from it](../../compat/not_x86/docs/app_library.md) by itself.
- **A phone whose largest heap is 768 MB** needs 1.5 GB, which have no room there. The main space comes behind the boot image, over the
  game's memory, and the large objects go to the bottom. An app with a limit of 256 MB still has 512 MB of it there. Here
  the app lends the place out of the main space.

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
| `zygote space`, `non moving space` | 8 to 16 | No | 64 MB in all with classes and other objects that never move, too short for the game. | `heap.cc` |
| bitmaps, card tables, mark stacks | 8 to 16 | They never lie there | The runtime asks for them without a limit of 4 GB. | `accounting/` |
| compiled code, app images, files | 8 to 16 | No | All of it can be in use at any time. | `runtime/jit` |

## How the loan works

`bridge.c` asks for the loan right before the game starts. `heap_loan.c` gives it only when all of this is true:

1. The heap's main space lies over the place or a part of it, under the copying collector's name, `main space (region space)`. It is private memory
   open for reading and writing and closed for running code (`rw-p`). Nothing else lies there. The loan is the part that
   the heap has.
2. The space begins at least 96 MB before the loan. The game's process has a few megabytes of Java objects, and the
   runtime lets such a heap grow to some 20 to 40 MB before it collects.
3. No page of the loan or of the 32 MB before it is in memory. A page that was used earlier and then dropped does not
   count. If the system does not say, there is no loan.

The app then takes the place out of the heap, and the game's library finds it free. When the game has stopped, or could
not start at all, the app gives the place back:

1. It puts empty pages there. If something else has taken the addresses by then, or the system refuses the pages, the
   loan stays open and the other steps are left out: the closed part before the loan stays closed, and the next report
   says `still lent to the game`.
2. It gives the pages their old name and opens the closed part. Whether the system does these two is not looked at.

After a failure to stop the game nothing is given back, since a part of the game may still use its memory.

Three things keep a run from being damaged without a word:

- **The game's memory is a file in memory** (`port/runtime/memory_linux.h`). When the runtime drops the pages of its free
  regions, private pages would come back empty. Those of a file keep their contents.
- **The last 16 MB before the loan are closed.** An object there ends the process at once, before one could reach the
  game.
- **The 16 MB before those have to stay empty.** While the game plays, the app looks at the pages 20 times a second. If
  one is in memory, or if the system does not say, it stops the game in the ordinary way, with its saves, and tells the
  player why. The size of the heap that Java reports would not do: for the first two seconds of a process it is the
  largest one allowed.

## Other ways, and what they cost

- **A process without a Java heap.** An app may start a program of its own, which has the low addresses to itself. It
  gets no window, no gamepads and no sound focus from Android, so all of these would have to go through a second
  process, and Android may end such a program at any time.
- **Another place or size for the heap.** Android sets both when the phone starts, for all apps. The one file with
  which an app can change them works only in an app that is open to a debugger, and with it the player's saves.
- **A second start.** Every process of an app is a copy of one that the phone made at its start, with the same places.

## What the tests show

`app/test/run.sh` lends and refuses with stand-ins for the main spaces, the large objects, the zygote space and a mapped
file, in the layout of a phone from a report too. In the
emulator `test.py` plays the game's start on loan while the stand-in heap drops the pages of all its free regions
about every 10 ms. Neither has a real Java runtime below the game: only a phone shows that.
