/* Expand a leading ~ or ~/ using port_home_path and its fallbacks.
   Keep the spelling as given if the path does not fit. */
static void port_path_put(struct port_text *text, const char *value)
{
	if (value[0] == '~' && (value[1] == '/' || !value[1]))
	{
		char home[512];
		if (port_home_path(home, sizeof(home)) == 0)
		{
			port_text_put(text, home);
			value++;
		}
	}
	else if (value[0] != '/')
		port_settings_folder_put(text);
	port_text_put(text, value);
}
