/* port/runtime/windows/log_words.h: the lines of the game's log by which the
   port's other Windows programs know what a game went through: a player's start
   (launch_windows.c), which says it as the game ends, and the check of the PC
   (pc_check_game.c) with its report (report.c). Each is a part of a line that the
   game's program writes. Who rewords such a line changes it here too: test.py
   looks for each in the sources. */
#ifndef PORT_LOG_WORDS_H
#define PORT_LOG_WORDS_H

/* The start and the end. LOG_BEGAN is in the log when the game begins with
   settings to tell, not during a look at the player's files. LOG_NO_PLACE
   says that the graphics memory's range of addresses is taken. The program
   can give up before it tries every new start. */
#define LOG_BEGAN "port runtime: this game's settings: "
#define LOG_STARTED_AGAIN "port runtime: a fixed place of the program was taken as it started"
#define LOG_NO_PLACE "'s fixed place ("
#define LOG_CANNOT_RUN "the game cannot run"
#define LOG_CRASH "port windows: crash: exception"
#define LOG_CRASH_IN_WORDS "port windows: the program crashed: "
#define LOG_NO_PHYSICS "start-up values were not found"
/* (a game that shows no new picture any more, and one that does again: port/link/standstill.c) */
#define LOG_STANDSTILL "port link: no new picture for "
#define LOG_WENT_ON "port link: a new picture again, after "

/* the player's copy of the game, and the folders the game writes in */
#define LOG_DATA "port link: game data: "
/* (the first line of the map packs has all of them in numbers, then come the faults in the player's words and the
   details of each pack, up to the folder's name. The log leaves out lines that do not fit.) */
#define LOG_PACKS "port runtime: map packs: "
#define LOG_PACK_FAULT LOG_PACKS "fault: "
#define LOG_PACK_DETAILS LOG_PACKS "pack "
#define LOG_PACK_FOLDER " The folder: "
/* (what a look at the player's files says of default.xbe: LOG_DATA, LOG_EXECUTABLE, and one of the two after it where the
   file is another program's or may not be opened) */
#define LOG_EXECUTABLE "the game's executable, " "default.xbe" ", "
#define LOG_EXECUTABLE_OTHER "is not one "
#define LOG_EXECUTABLE_SHUT "cannot be opened"
#define LOG_COPY "port link: disc image: "
#define LOG_COPY_WHOLE LOG_COPY "all files are copied"
#define LOG_DRIVES "port runtime: drives: "
#define LOG_DISK_FULL " is full: the "
#define LOG_NOT_WRITABLE LOG_DRIVES "the game may not write in "
#define LOG_FOLDER_GONE " is no longer there: its drive was unplugged"
#define LOG_DISK_FAILS "The drive was unplugged, its network is down, or it is failing."

/* The picture and what drew it. LOG_DRAWN stops at the letter that "on" and
   "off" share, so it finds both lines. LOG_VULKAN_ON: a driver of Vulkan's
   drew it. LOG_BY_SOFTWARE: that driver is itself a program on the processor.
   LOG_BY_PROCESSOR: the port drew it on the processor instead. The frame
   count precedes LOG_FRAMES and the frame rate follows it. */
#define LOG_DRAWN "graphics: Vulkan backend o"
#define LOG_VULKAN_ON "graphics: Vulkan backend on"
#define LOG_BY_PROCESSOR "graphics: Vulkan backend off"
#define LOG_BY_SOFTWARE LOG_VULKAN_ON " (llvmpipe"
#define LOG_FRAMES " frames shown ("

/* The sound. LOG_SILENT: the output asked for by name cannot be used, the
   sound host did not answer, or the output stopped. LOG_SILENT_BY_ITSELF: no
   output was asked for by name, and none opened. LOG_LOST_SOUND and
   LOG_SOUND_BACK: there is no sound device now, and one opened.
   LOG_NO_MUSIC: the music cannot be played. */
#define LOG_SILENT ", using silence"
#define LOG_SILENT_BY_ITSELF "silence, as no way to the speakers opened"
#define LOG_LOST_SOUND "output: no sound device now"
#define LOG_SOUND_BACK "output: a sound device opened"
#define LOG_NO_MUSIC "music is silent"

/* the game closed itself, as it was running out of memory addresses */
#define LOG_OUT_OF_ADDRESSES "The game was running out of memory addresses"

/* what cannot be used of the player's settings file, of the keys in it, and of a file of keys */
#define LOG_SETTINGS "port runtime: settings: "
#define LOG_KEYS "map: \""
#define LOG_KEYS_FILE "map: the file "

/* the network */
#define LOG_PORT_NOT_BOUND "cannot bind the game's port"
#define LOG_OTHER_PORTS "port online: another program on this PC has the ports "
#define LOG_OTHER_BUILD " was built from another state of the port: "

#endif
