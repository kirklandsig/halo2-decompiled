/* Check how the settings reader resolves paths on 64-bit Linux.
   clang -std=c99 -O1 -Wno-ignored-attributes -Iport/platform -ffunction-sections -fdata-sections -Wl,--gc-sections \
       port/runtime/linux/settings_path_test.c -o build/settings_path_test && build/settings_path_test
*/
#include "../settings.c"

/* Keep the test independent of the user's home folder. */
int port_home_path(char *folder, size_t size) { return -1; }

int main(void)
{
	static const struct { const char *file, *relative; } cases[] = {
		{"settings.txt", "data"}, {"/settings.txt", "/data"},
		{"a/b\\settings.txt", "a/b\\data"}, {"a\\b/settings.txt", "a\\b/data"}};
	size_t i;
	for (i = 0; i < sizeof(cases) / sizeof(cases[0]); i++)
	{
		struct port_text text = {0};
		strcpy(port_settings_path, cases[i].file);
		port_path_put(&text, "data");
		if (text.failed || strcmp(text.data, cases[i].relative))
			return 1;
		free(text.data);
	}
	return 0;
}
