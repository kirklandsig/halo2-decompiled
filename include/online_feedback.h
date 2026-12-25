/* Sends feedback about another player, asks the online service whether it has new content to download, and
   walks through the downloaded content on the hard disk. */

#ifndef ONLINE_FEEDBACK_H
#define ONLINE_FEEDBACK_H

#include <xtl.h>
#include <xonline.h>

/* Sends feedback about the player with the given identifier through an online task (type 22). kind is an
   index into types: 0 and 1 are praise, the others complaints. The task disposes of itself when it is
   done (flag 8). */
void __fastcall online_feedback_send(const XUID *xuid, DWORD controller_index, long kind);

/* Starts the online task (type 13) that asks for new content; the task or NONE. */
long __fastcall online_offering_check_new_content(void);

extern bool g_online_offering_has_unseen_downloads;

#endif
