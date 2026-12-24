// @flags /O1 /Gr
/* Leaving the game for another program: the demos and the content downloader on the disc, and the pages of
   the console's dashboard. A disc launch returns only if the program is missing. */

#include "base_definitions.h"
#include <xtl.h>
#include <xonline.h>
#include "files.h"

s_file_path_record *file_ref_create(s_file_path_record *file, bool replace, const char *name);
bool file_ref_exists(s_file_path_record *file);

void main_finish_background_work(void);
void online_logon_end(void);

/* Each disc program has a flag for its pending check and another for the result. */
bool g_xbox_disc_demos_unchecked = true;
bool g_xbox_disc_downloader_unchecked = true;
bool g_xbox_disc_demos_found;
bool g_xbox_disc_downloader_found;

/* Finishes the background work and keeps the picture on the screen before another program starts. The online
   logon stays only for the dashboard's account management page (4). */
// @retail 0x22376b
void xbox_prepare_image_launch(long type)
{
	main_finish_background_work();
	if (type != 4)
	{
		online_logon_end();
	}
	D3DDevice_PersistDisplay();
}

/* Tells whether the disc has the demos. The disc is only checked once. */
// @retail 0x223784
bool xbox_disc_has_demos(void)
{
	if (g_xbox_disc_demos_unchecked)
	{
		s_file_path_record file;

		if (file_ref_create(&file, false, "d:\\XDemos\\XDemos.xbe") && file_ref_exists(&file))
		{
			g_xbox_disc_demos_found = true;
		}
		g_xbox_disc_demos_unchecked = false;
	}
	return g_xbox_disc_demos_found;
}

/* Starts the demos if the disc has them. If that fails, the dashboard starts instead. */
// @retail 0x2237d4
void xbox_start_disc_demo_menu(void)
{
	if (xbox_disc_has_demos())
	{
		LAUNCH_DATA launch_data = { 0 };

		xbox_prepare_image_launch(0);
		XLaunchNewImage("d:\\XDemos\\XDemos.xbe", &launch_data);
		XLaunchNewImage(NULL, &launch_data);
		for (;;)
		{
		}
	}
}

/* Tells whether the disc has the downloader. The disc is only checked once. */
// @retail 0x22382b
bool xbox_disc_has_downloader(void)
{
	if (g_xbox_disc_downloader_unchecked)
	{
		s_file_path_record file;

		if (file_ref_create(&file, false, "d:\\Downloader.xbe") && file_ref_exists(&file))
		{
			g_xbox_disc_downloader_found = true;
		}
		g_xbox_disc_downloader_unchecked = false;
	}
	return g_xbox_disc_downloader_found;
}

// Starts the downloader if the disc has it and passes on the online logon, if there is one.
// @retail 0x22387b
void xbox_launch_content_downloader(void)
{
	if (xbox_disc_has_downloader())
	{
		LD_DOWNLOADER launch_data = { 0 };
		XONLINE_LOGON_STATE logon_state;

		if (SUCCEEDED(XOnlineSaveLogonState(&logon_state)))
			launch_data.LogonState = logon_state;
		xbox_prepare_image_launch(0);
		XLaunchNewImage("d:\\Downloader.xbe", (PLAUNCH_DATA)&launch_data);
		XLaunchNewImage(NULL, (PLAUNCH_DATA)&launch_data);
		for (;;)
		{
		}
	}
}

/* The dashboard receives the reason, context and parameters in a full launch data buffer. */
struct s_dashboard_launch_data
{
	LD_LAUNCH_DASHBOARD dashboard;
	byte unused[MAX_LAUNCH_DATA_SIZE - sizeof(LD_LAUNCH_DASHBOARD)];
};

/* Starts the dashboard at a page: 0 main menu, 1 memory, 2 network configuration, 3 new account, 4 account
   management, 5 online menu. The meaning of the context and the parameters depends on the page. */
// @retail 0x2238f4
void xbox_open_system_menu(long page, dword context, dword parameter1, dword parameter2)
{
	dword reasons[6] = { XLD_LAUNCH_DASHBOARD_MAIN_MENU, XLD_LAUNCH_DASHBOARD_MEMORY, XLD_LAUNCH_DASHBOARD_NETWORK_CONFIGURATION,
		XLD_LAUNCH_DASHBOARD_NEW_ACCOUNT_SIGNUP, XLD_LAUNCH_DASHBOARD_ACCOUNT_MANAGEMENT, XLD_LAUNCH_DASHBOARD_ONLINE_MENU };
	s_dashboard_launch_data launch_data = { 0 };

	xbox_prepare_image_launch(page);
	launch_data.dashboard.dwReason = reasons[page];
	launch_data.dashboard.dwContext = context;
	launch_data.dashboard.dwParameter1 = parameter1;
	launch_data.dashboard.dwParameter2 = parameter2;
	XLaunchNewImage(NULL, (PLAUNCH_DATA)&launch_data);
	for (;;)
	{
	}
}
