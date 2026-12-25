/* Leaving the game for another program: the demos and the content downloader on the disc, and the pages of
   the console's dashboard. */

#ifndef XBOX_IMAGE_LAUNCH_H
#define XBOX_IMAGE_LAUNCH_H

#include "base_definitions.h"

/* Starts the demos if the disc has them. If that fails, the dashboard starts instead. */
void __fastcall xbox_start_disc_demo_menu(void);

/* Starts the downloader if the disc has it and passes on the online logon, if there is one. */
void __fastcall xbox_launch_content_downloader(void);

/* Starts the dashboard at a page: 0 main menu, 1 memory, 2 network configuration, 3 new account, 4 account
   management, 5 online menu. The meaning of the context and the parameters depends on the page. */
void __fastcall xbox_open_system_menu(long page, dword context, dword parameter1, dword parameter2);

#endif
