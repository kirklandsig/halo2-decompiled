// @flags /O2 /arch:SSE /Gr

#include "globals.h"
#include "unit_record.h"
#include "bit_vector.h"
#include "unit_active_camouflage.h"
#include "unit_player_and_surface_entities.h"
#include "simulation_entity_create.h"

// From full strength, the main fade takes four seconds at rate 1. The extended fade
// takes three seconds regardless of rate. unit_camouflage_update runs both fades.
// @retail 0xd0e00
void unit_end_active_camouflage(long unit_index, real rate)
{
	s_unit_record *unit = UNIT_RECORD_AT(unit_index);
	bit_vector_set(&unit->state_flags, _unit_camouflage_active_bit, false);
	bit_vector_set(&unit->state_flags, _unit_extended_camouflage_bit, false);
	unit->camouflage_fade_rate = rate * k_unit_camouflage_fade_rate;

	unit = UNIT_RECORD_AT(unit_index);
	if (unit->replication_entity_index != NONE)
		simulation_entity_mark_changed(unit->replication_entity_index, k_unit_update_camouflage);
}
