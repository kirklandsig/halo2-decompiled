// @flags /O2 /GL-
// Preserve the solver's two retail validation paths and their failure notices.
#include "physlib_solver_startup.h"

// Storage for externally supplied validation data. Leave the gate disabled
// until the retail checks succeed; no retail key material is embedded.
unsigned long g_445470;
char *g_46fbf0;
long g_415440;
char g_415444[4];
char g_415460[120];
char g_4154d8[64];
unsigned char g_480c60;
long __cdecl physlib_get_current_time();
void __cdecl physlib_report_error_message(char const *message);

static __forceinline char const *physlib_solver_find_dash(char const *text)
{
	while (*text != '-')
	{
		if (!*text) return 0;
		++text;
	}
	return text;
}

static __forceinline unsigned long physlib_solver_startup_read_letters(char const *last)
{
	return ((unsigned long)(*last - 'A') << 28)
		| ((unsigned long)(last[-1] - 'A') << 24)
		| ((unsigned long)(last[-2] - 'A') << 20)
		| ((unsigned long)(last[-3] - 'A') << 16)
		| ((unsigned long)(last[-4] - 'A') << 12)
		| ((unsigned long)(last[-5] - 'A') << 8)
		| ((unsigned long)(last[-6] - 'A') << 4)
		| (unsigned long)(last[-7] - 'A');
}

// The start-up of the physics library's solver.
// @retail 0x31c7d0
void __cdecl physlib_solver_startup()
{
	if (g_445470)
	{
		unsigned long hash = physlib_solver_startup_value_from_text(g_46fbf0);
		if (g_445470 == hash) g_480c60 = 1;
		else physlib_report_error_message(g_4154d8);
		return;
	}
	long now = physlib_get_current_time();
	char const *separator = physlib_solver_find_dash(g_46fbf0);
	if (!separator) { physlib_report_error_message(g_415460); return; }
	char const *label = separator + 1;
	separator = physlib_solver_find_dash(label);
	if (!separator) { physlib_report_error_message(g_415460); return; }
	for (long i = 0; label + i != separator; i++)
	{
		if (!label[i] || !g_415444[i] || label[i] != g_415444[i])
		{
			physlib_report_error_message(g_415460);
			return;
		}
	}
	unsigned long encoded = physlib_solver_startup_read_letters(separator + 8);
	long expires = (long)(encoded ^ g_415440);
	expires -= expires % 86400;
	if (expires > now && (long)((unsigned long)expires - (unsigned long)now) < 15552000L)
		g_480c60 = 1;
	else physlib_report_error_message(g_415460);
}
