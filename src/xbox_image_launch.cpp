// @flags /O1 /Gr
/* Leaving the game for the disc's demos or content downloader, or for a page of the dashboard, the console's own menu.
   A failed disc check leaves the game running. If launching a disc program returns,
   the game tries the dashboard and then waits forever. */

#include "base_definitions.h"
#include <xtl.h>
#include <xonline.h>
#include "files.h"
#include "xbox_image_launch.h"
#include "main_requests.h"
#include "online_logon.h"
#include "dialog_callbacks.h"

enum
{
	k_dashboard_page_count = _dashboard_page_online_menu + 1
};

/* Each disc program has a flag for its pending check and another for the result. */
bool g_xbox_disc_demos_unchecked = true;
bool g_xbox_disc_downloader_unchecked = true;
bool g_xbox_disc_demos_found;
bool g_xbox_disc_downloader_found;

/* Prepares the game to launch another program. Cancels the active map copy, waits for saved game storage
   and keeps the picture on the screen. The online logon stays only for the dashboard's account management page. */
// @retail 0x22376b
void xbox_prepare_image_launch(long page)
{
	main_finish_background_work();
	if (page != _dashboard_page_account_management)
	{
		online_logon_end();
	}
	D3DDevice_PersistDisplay();
}

/* Tells whether the disc has the demos. Checks the disc only once. */
// @retail 0x223784
bool xbox_disc_has_demos(void)
{
	if (g_xbox_disc_demos_unchecked)
	{
		s_file_location file;

		if (file_ref_create(&file, false, "d:\\XDemos\\XDemos.xbe") && file_ref_exists(&file))
		{
			g_xbox_disc_demos_found = true;
		}
		g_xbox_disc_demos_unchecked = false;
	}
	return g_xbox_disc_demos_found;
}

/* Starts the demo menu if the disc has it. If the launch returns, tries the dashboard and waits forever. */
// @retail 0x2237d4
void xbox_start_disc_demo_menu(void)
{
	if (xbox_disc_has_demos())
	{
		LAUNCH_DATA launch_data = { 0 };

		// The page only decides whether the online logon ends, as it does here.
		xbox_prepare_image_launch(_dashboard_page_main_menu);
		XLaunchNewImage("d:\\XDemos\\XDemos.xbe", &launch_data);
		XLaunchNewImage(NULL, &launch_data);
		for (;;)
		{
		}
	}
}

/* Tells whether the disc has the content downloader. Checks the disc only once. */
// @retail 0x22382b
bool xbox_disc_has_downloader(void)
{
	if (g_xbox_disc_downloader_unchecked)
	{
		s_file_location file;

		if (file_ref_create(&file, false, "d:\\Downloader.xbe") && file_ref_exists(&file))
		{
			g_xbox_disc_downloader_found = true;
		}
		g_xbox_disc_downloader_unchecked = false;
	}
	return g_xbox_disc_downloader_found;
}

// Starts the content downloader if the disc has it. Saves the online logon for the downloader before launch
// preparation ends it. A failed save still allows the launch.
// @retail 0x22387b
void xbox_launch_content_downloader(void)
{
	if (xbox_disc_has_downloader())
	{
		LD_DOWNLOADER launch_data = { 0 };
		XONLINE_LOGON_STATE logon_state;

		if (SUCCEEDED(XOnlineSaveLogonState(&logon_state)))
		{
			launch_data.LogonState = logon_state;
		}
		xbox_prepare_image_launch(_dashboard_page_main_menu);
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

/* Starts the dashboard at a page (e_dashboard_page) and never returns. The meaning of the context and
   the parameters depends on the page. */
// @retail 0x2238f4
void xbox_open_system_menu(long page, dword context, dword parameter1, dword parameter2)
{
	dword reasons[k_dashboard_page_count] =
	{
		XLD_LAUNCH_DASHBOARD_MAIN_MENU,
		XLD_LAUNCH_DASHBOARD_MEMORY,
		XLD_LAUNCH_DASHBOARD_NETWORK_CONFIGURATION,
		XLD_LAUNCH_DASHBOARD_NEW_ACCOUNT_SIGNUP,
		XLD_LAUNCH_DASHBOARD_ACCOUNT_MANAGEMENT,
		XLD_LAUNCH_DASHBOARD_ONLINE_MENU
	};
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
