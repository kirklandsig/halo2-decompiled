/* The globals of the packet link, the message gateway and the search for games on the system link. The file
   that includes this one defines s_system_link_globals first. */

#ifndef SYSTEM_LINK_GLOBALS_H
#define SYSTEM_LINK_GLOBALS_H

/* network_create_subsystems sets the link and gateway. network_shut_down_subsystems clears the block.
   system_link_search_start supplies search_results with search_slot_count entries of 0x784 bytes. */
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
