#ifndef SYSTEM_LINK_GLOBALS_H
#define SYSTEM_LINK_GLOBALS_H

/* the network globals block at g_network_link_globals: set by the network initialize,
   cleared by the network dispose; the system link globals (0x4d8eb4) sit
   at +0xc. The including file defines s_system_link_globals first. */
struct s_network_link_globals
{
	bool initialized;
	byte unknown01[3];
	void *link;
	void *gateway;
	s_system_link_globals system_link;
	long search_slot_count;
	void *search_results;
};
extern s_network_link_globals g_network_link_globals;

#endif
