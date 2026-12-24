// @flags /O1 /Gr
/* XBOX_IMAGE_LAUNCH.CPP: the demo disc's demos
   and the content downloader, launched as other images */

#include "base_definitions.h"
#include <xtl.h>
#include <xonline.h>
#include "files.h"

s_file_path_record *file_ref_create(s_file_path_record *file, bool replace, const char *name);
bool file_ref_exists(s_file_path_record *file);

void main_finish_background_work(void);
void online_logon_end(void);

/* whether the demos and the downloader are on the disc, and whether that
   still has to be checked */
bool g_xbox_disc_demos_unchecked = true;
bool g_xbox_disc_downloader_unchecked = true;
bool g_xbox_disc_demos_found;
bool g_xbox_disc_downloader_found;

/* shuts the game down before another image is launched */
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

/* whether the disc has the demos */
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

/* launches the demos */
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

/* whether the disc has the downloader */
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

// Launches the disc downloader if present and passes the saved online logon state when available.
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

/* the dashboard launch data: the reason, then the context and parameters */
struct s_dashboard_launch_data
{
	LD_LAUNCH_DASHBOARD dashboard;
	byte unused[MAX_LAUNCH_DATA_SIZE - sizeof(LD_LAUNCH_DASHBOARD)];
};

/* launches the dashboard at one of its pages */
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
