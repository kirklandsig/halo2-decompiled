#include "base_definitions.h"

/* Values assigned by retail startup initializers 377670, 377690, 3776b0, 3776d0: the default
   field of view (70 degrees), its range (1 to 110 degrees) and the largest scale. */
real g_54e854;
real g_54e858;
real g_54e85c;
real g_54e860;

struct c_view_limits_initializer
{
	c_view_limits_initializer()
	{
		g_54e854 = 1.22173047f;
		g_54e858 = 0.0174532924f;
		g_54e85c = 1.91986215f;
		g_54e860 = 50000.0f;
	}
};

static c_view_limits_initializer initialize_view_limits;

#if GAME_BUILD
/* Values that are zero in retail's image and that only its start-up code stores: without this part the game would run
   with zeros. They stand here because the globals' own files leave them out for the checker's sake. */
#include "slot_handler.h"
#include "pending_messages.h"

/* the behaviors' masks, each copied from its own constant (as actor_behavior_vehicle_board.cpp has it) */
extern s_slot_handler_1 g_47d930;
extern s_slot_handler_2x g_47df60;
extern s_slot_handler_2x g_47e648;
extern s_slot_handler_1 g_47ebf8;
extern s_slot_handler_2 g_47efa8;
extern s_slot_handler_0 g_47f7dc;
long g_46f38c = 0x1ffc; // verified at 0x46f38c
long g_46f66c = 0x7ff;  // verified at 0x46f66c
long g_46fabc = 0x7fc;  // verified at 0x46fabc
long g_46fbbc = 0x17fc; // verified at 0x46fbbc
long g_46fbe0 = 0x780;  // verified at 0x46fbe0
long g_470b48 = 0x7f8;  // verified at 0x470b48
static c_slot_mask_initializer initialize_mask_47d930(g_47d930.head.mask, g_46f38c);      // retail 0x377990
static c_slot_mask_initializer initialize_mask_47df60(g_47df60.base.head.mask, g_46f66c); // retail 0x377b10
static c_slot_mask_initializer initialize_mask_47e648(g_47e648.base.head.mask, g_46fabc); // retail 0x377c40
static c_slot_mask_initializer initialize_mask_47ebf8(g_47ebf8.head.mask, g_46fbbc);      // retail 0x377d70
static c_slot_mask_initializer initialize_mask_47efa8(g_47efa8.head.mask, g_46fbe0);      // retail 0x377df0
static c_slot_mask_initializer initialize_mask_47f7dc(g_47f7dc.mask, g_470b48);           // retail 0x378560

/* The detail objects are drawn up to 8, 16 and 24 units by class (0x376810) and fade from 5 1/3, 10 2/3 and 16 units
   on: 1 / (far - near) (0x376850) and far / (far - near) (0x3768c0), as retail's code rounds them. */
extern real g_525980[3], g_52598c[3], g_525998[3];
struct c_detail_distance_initializer
{
	c_detail_distance_initializer()
	{
		g_525980[0] = 8.0f;
		g_525980[1] = 16.0f;
		g_525980[2] = 24.0f;
		g_52598c[0] = 0.375000030f;
		g_52598c[1] = 0.187500015f;
		g_52598c[2] = 0.125f;
		g_525998[0] = 3.00000024f;
		g_525998[1] = 3.00000024f;
		g_525998[2] = 3.0f;
	}
};
static c_detail_distance_initializer initialize_detail_distances;

/* The response of a projectile to a material its definition doesn't list (0x376dd0): its three effect references are
   empty, a group and no index each. Everything else in it is zero. */
struct s_projectile_material_response;
extern s_projectile_material_response g_547660;
struct c_default_response_initializer
{
	c_default_response_initializer()
	{
		long *response = (long *)&g_547660;
		response[0x04 / 4] = 'effe';
		response[0x08 / 4] = NONE;
		response[0x2c / 4] = 'effe';
		response[0x30 / 4] = NONE;
		response[0x40 / 4] = 'effe';
		response[0x44 / 4] = NONE;
	}
};
static c_default_response_initializer initialize_default_response;

/* the first flag of the four files kept online, set when each object is built (0x376a30, 0x376a70, 0x376a90,
   0x3778b0) */
struct s_online_file;
struct s_game_variant_globals;
extern s_online_file g_477058;
extern s_pending_message_header g_479750, g_479780;
extern s_game_variant_globals g_47d8f4;
struct c_online_files_initializer
{
	c_online_files_initializer()
	{
		((s_pending_message_header *)&g_477058)->flags |= 1;
		g_479750.flags |= 1;
		g_479780.flags |= 1;
		((s_pending_message_header *)&g_47d8f4)->flags |= 1;
	}
};
static c_online_files_initializer initialize_online_files;

/* Retail's start-up also points the voice modes' table (g_52731c, by 0x3769f0) at four objects of the voice library.
   The library is not in this source, and the port's own takes any mode, so the table stays empty. */
#endif
