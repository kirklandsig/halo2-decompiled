/* A rooted path or drive letter supplies its own starting point.
   A leading tilde is part of the file name on Windows. */
static void port_path_put(struct port_text *text, const char *value)
{
	if (value[0] != '\\' && value[0] != '/' && !(value[0] && value[1] == ':'))
		port_settings_folder_put(text);
	port_text_put(text, value);
}
