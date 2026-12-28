/* Check path resolution and reported setting sources on 64-bit Linux.
   clang -std=c99 -O1 -Wno-ignored-attributes -Iport/platform -ffunction-sections -fdata-sections -Wl,--gc-sections \
       port/runtime/linux/settings_path_test.c -o build/settings_path_test && build/settings_path_test
*/
#include "../settings.c"

/* Keep the test independent of the user's home folder. */
int port_home_path(char *folder, size_t size) { return -1; }

/* Check which settings port_settings_differing lists: one that the file sets to its default, but none that the environment
   sets to that value. Return zero if both are right. */
static int test_setting_sources(void)
{
	static const char line[] = "HALO2_PORT_LOG_MB = 8";
	const char *name, *value;
	enum port_setting_from from;
	int at = 0;
	if (clearenv() || setenv("HALO2_PORT_LOG_MB", "8", 1))
		return 1;
	if (port_settings_differing(&at, &value, &from))
		return 1;
	port_settings_take(line, sizeof(line) - 1);
	if (setenv(PORT_FILE_FIRST, "HALO2_PORT_LOG_MB", 1))
		return 1;
	at = 0;
	name = port_settings_differing(&at, &value, &from);
	return !name || strcmp(name, "HALO2_PORT_LOG_MB") || strcmp(value, "8") || from != PORT_SETTING_FILE ||
		port_settings_differing(&at, &value, &from) != NULL;
}

int main(void)
{
	static const struct { const char *file, *expected_path; } cases[] = {
		{"settings.txt", "data"}, {"/settings.txt", "/data"},
		{"a/b\\settings.txt", "a/b\\data"}, {"a\\b/settings.txt", "a\\b/data"}};
	size_t i;
	for (i = 0; i < sizeof(cases) / sizeof(cases[0]); i++)
	{
		struct port_text text = {0};
		strcpy(port_settings_path, cases[i].file);
		port_path_put(&text, "data");
		if (text.failed || strcmp(text.data, cases[i].expected_path))
			return 1;
		free(text.data);
	}
	return test_setting_sources();
}
