/* port/compat/console_results/damage_kinds.h: every value that a byte can have, handed on as a kind of damage, for
   damage_kind_*.cpp. The console's build calls that byte a bool in places and copies it whole; clang, unoptimised,
   copies its lowest bit alone. */

static int port_wrong, port_kind_8, port_kind_3;

static void port_arrived(int kind, int arrived)
{
	port_wrong += arrived != kind;
	if (kind == 8)
	{
		port_kind_8 = arrived;
	}
	if (kind == 3)
	{
		port_kind_3 = arrived;
	}
}

static void port_check_kinds(char const *what)
{
	printf("a kind of 8 arrives as %d, a kind of 3 as %d; %d of 256 wrong\n", port_kind_8, port_kind_3, port_wrong);
	port_check(!port_wrong && port_kind_8 == 8 && port_kind_3 == 3, what);
}
