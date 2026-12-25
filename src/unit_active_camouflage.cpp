// @flags /O2 /arch:SSE /Gr

#include "globals.h"
#include "unit_record.h"
#include "bit_vector.h"
#include "unit_active_camouflage.h"
#include "unit_player_and_surface_entities.h"
#include "simulation_entity_create.h"

enum { _unit_extended_camouflage_bit = 4 };
#define k_camouflage_fade_rate 0.25f

// Clearing both flags starts the two fades in unit_camouflage_update. At rate 1 the
// main fade takes four seconds from full strength. The extended fade takes three.
// @retail 0xd0e00
void unit_end_active_camouflage(long unit_index, real rate)
{
	s_unit_record *unit = UNIT_RECORD_AT(unit_index);
	bit_vector_set(&unit->state_flags, _unit_camouflage_active_bit, false);
	bit_vector_set(&unit->state_flags, _unit_extended_camouflage_bit, false);
	unit->camouflage_fade_rate = rate * k_camouflage_fade_rate;

	unit = UNIT_RECORD_AT(unit_index);
	if (unit->replication_entity_index != NONE)
		simulation_entity_mark_changed(unit->replication_entity_index, k_unit_update_camouflage);
}
