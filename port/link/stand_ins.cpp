/* port/link/stand_ins.cpp: stand-ins a run asks for, for game globals that
   nothing in the game source sets but that a run past a given point needs.

   Each stand-in is off unless port/link.py's --stand-in NAME asks for it
   (link.py then compiles this file with PORT_LINK_STAND_IN_NAME defined;
   with none asked the file is empty). A stand-in never replaces the game's
   own definition: the game file still defines the global, and the
   stand-in only gives it a value before the game's main runs, so the
   game's objects and the image's lists are the same with or without it.
   When it sets the value it says so on the standard output, as
   "port link: stand-in: ...", and link.py lists those lines in run.txt
   (printf and fflush, which the compiler layer's stdio.h declares).
   The global stays the game source's question (port/link/README.md, "Where
   the run stops"); a stand-in is how a measurement passes it meanwhile.
   A block goes once the game source answers its question: link.py leaves
   out a stand-in whose global the game source fills itself in the link,
   so the game's own value is made.

   Built as a game file is (port/link.py builds port/link/*.cpp with the
   game's own command), so each global below has the game's object name on
   every compiler and target: the declarations are the game's own.

   No stand-in is offered now. The last one, for stop 8 (g_484b38, the
   physics solver's scratch block: a zero-filled record of its own), was
   retired in round 332: the game source's start-up registration record
   for the solver's workspace (src/unknown_2d7540.cpp, inside its
   GAME_BUILD block) makes the game's own block into the global, and the
   stand-in, which filled it before the game's main ran, kept the game's
   start-up from making it (the menus ran on the stand-in's record until
   the game made its services again at the first level's load). */
