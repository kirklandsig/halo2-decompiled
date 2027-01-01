/* port/runtime/game_files.h: the folder beside the program that the files of a disc image can be copied to.

   port/link/first_start.c can copy them there. When choosing a folder automatically, the launchers
   (launch_windows.c, linux/play.sh) and PC checks (windows/pc_check_base.c, linux/check-pc.sh)
   can look here if they find no maps beside the program. The shell scripts write the two names out. */
#ifndef PORT_GAME_FILES_H
#define PORT_GAME_FILES_H

#define PORT_GAME_FILES "game files"
/* A note in the folder while its files are copied. An interrupted copy leaves it behind, and then neither the
   launchers nor the check of the PC choose the folder by themselves. */
#define PORT_COPY_BEGUN "copy-begun.txt"

#endif
