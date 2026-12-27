/* Named object placements in the loaded scenario. s_scenario_name_table views the object name table of
   s_loaded_scenario. */

#ifndef SCENARIO_NAMED_OBJECTS_H
#define SCENARIO_NAMED_OBJECTS_H

#include "base_definitions.h"
#include "layout_checks.h"

enum { k_scenario_object_name_length = 0x20 };

// A scenario name identifies a placement by object type and index. An index of NONE means
// the name has no placement.
struct s_scenario_object_name
{
	char name[k_scenario_object_name_length];
	short type;
	short placement_index;
};
CHECK_SIZE(s_scenario_object_name, 0x24);
CHECK_OFFSET(s_scenario_object_name, placement_index, 0x22);

struct s_scenario_name_table
{
	byte unknown00[0x48];
	long object_name_count;
	s_scenario_object_name *object_names;
};
CHECK_OFFSET(s_scenario_name_table, object_name_count, 0x48);
CHECK_OFFSET(s_scenario_name_table, object_names, 0x4c);

#endif
