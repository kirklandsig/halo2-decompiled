# A slow frame in the log

A frame longer than 60 ms, and half as long again as those before it, gets a line
in the log with its causes in words, the longest first, which a player who sees the
game stutter can send (`HALO2_PORT_SLOW_FRAMES`):

    graphics: a slow frame, 1:05 into the run: 200 ms, those before it 33. 120 ms the card's driver made 2 shaders that nothing had drawn with before; 40 ms 30 textures were made ready for the card (12.4 MB); ...

The words tell work from waiting:

| Words | What it was |
| --- | --- |
| the game worked and drew | the processor time of the game's thread: its own code, vertices, triangles. A loop that waits is not in it |
| the game waited for (its checkpoint, a level's data, a map's copy on its way to the disk, a save, a file) | a loop of the game that asks for the end of some file work, named by the file the file thread had in hand. "Memory or another thread": it had none |
| the game held 2 pictures back | after a return to a checkpoint, a cut or a new part of a level the game makes three pictures and shows the last, once its textures and shapes are read. The console does the same: 100 ms on any processor |
| waited for the display | the frame did little else: the one before it was late, or the PC was |
| the game's thread stood still | it had no processor, or it read a file itself |

After 24 lines one comes every four seconds at most; a last one sums them up.

**A rate that stays low** is another matter: a picture that takes 45 ms again and again is
no slow one beside those before it. When fewer than 28 pictures a second came for two
seconds (at 50 Hz fewer than 23), the parts of the next 30 are timed, and if those were
slow too a line has their mean, again every 900 pictures while it lasts:

    graphics: 22.2 pictures a second, 1:03 into the run. One took 45.0 ms: 21.8 the game, 3.0 triangles and clears, 7.0 vertices, 2.3 textures compared, 11.0 waiting for the card (a picture the game reads: 10.5, 21.0 times; ...). In it: draws 412, triangles 31200, passes 2, copies 21, pictures brought back from the card 21, textures compared 168 (10752 KB)

A wait that comes many times in a picture, or a picture brought back in every one, is a
fault of the port's. Until the rate falls this costs an addition a frame.
