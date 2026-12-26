/* port: the console's settings (language, video standard and flags, game
   region), launching another program or the dashboard, loadable code
   sections and the floating-point state calls, as the game uses them.
   Part of the platform layer's xtl.h; port/runtime has the calls.

   Values were read from the game's own compiled code: console_get_region
   (regions), xbox_open_system_menu (dashboard reasons, 0xc00 bytes of launch
   data), launch_data_check_demo (launch information). The game declares the
   automatic sign-in flag call itself. */
#ifndef PORT_SYSTEM_SETTINGS_H
#define PORT_SYSTEM_SETTINGS_H

#include "system_types.h"

/* game regions */
#define XC_GAME_REGION_NA 0x00000001
#define XC_GAME_REGION_JAPAN 0x00000002
#define XC_GAME_REGION_RESTOFWORLD 0x00000004
#define XC_GAME_REGION_MANUFACTURING 0x80000000

/* launch data: what a program hands the next one it starts */
#define MAX_LAUNCH_DATA_SIZE 0xc00
typedef struct port_launch_data
{
	BYTE port_data[MAX_LAUNCH_DATA_SIZE];
} LAUNCH_DATA, *PLAUNCH_DATA;

/* the kind of launch data a program was started with */
#define LDT_TITLE 0

/* launch data for the dashboard: the page to open, then its context and
   two parameters */
typedef struct port_launch_dashboard
{
	DWORD dwReason;
	DWORD dwContext;
	DWORD dwParameter1;
	DWORD dwParameter2;
} LD_LAUNCH_DASHBOARD;

/* the dashboard pages the game opens */
#define XLD_LAUNCH_DASHBOARD_MAIN_MENU 0
#define XLD_LAUNCH_DASHBOARD_MEMORY 2
#define XLD_LAUNCH_DASHBOARD_NETWORK_CONFIGURATION 6
#define XLD_LAUNCH_DASHBOARD_NEW_ACCOUNT_SIGNUP 7
#define XLD_LAUNCH_DASHBOARD_ACCOUNT_MANAGEMENT 8
#define XLD_LAUNCH_DASHBOARD_ONLINE_MENU 9

#ifdef __cplusplus
extern "C" {
#endif

/* settings */
DWORD WINAPI XGetLanguage(void);
DWORD WINAPI XGetVideoStandard(void);
DWORD WINAPI XGetVideoFlags(void);
DWORD WINAPI XGetGameRegion(void);

/* launching (narrow-character form): the port rejects paths and exits on a dashboard request */
DWORD WINAPI XGetLaunchInfo(DWORD *type, LAUNCH_DATA *data);
void WINAPI XLaunchNewImage(const char *path, PLAUNCH_DATA data);

/* loadable code and data sections, by name (narrow-character forms in the
   game's build). The port returns a stand-in and frees nothing. */
void *WINAPI XLoadSection(const char *name);
void WINAPI XFreeSection(const char *name);

/* saving and restoring the floating-point state around work that uses it */
void WINAPI XSaveFloatingPointStateForDpc(void);
void WINAPI XRestoreFloatingPointStateForDpc(void);

#ifdef __cplusplus
}
#endif

#endif
