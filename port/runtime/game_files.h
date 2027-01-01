/* port/runtime/game_files.h: the folder beside the program that the files of a disc image can be copied to.

   port/link/first_start.c copies them there. Every later start looks for the folder (launch_windows.c, linux/play.sh),
   and so does the check of the PC (windows/pc_check_base.c, linux/check-pc.sh). The shell scripts write the two names
   out. */
#ifndef PORT_GAME_FILES_H
#define PORT_GAME_FILES_H

#define PORT_GAME_FILES "game files"
/* a note in the folder while the files are copied. A copy that was broken off still has it, and no start plays from that */
#define PORT_COPY_BEGUN "copy-begun.txt"

#endif
