/* Draws the particles of one location as models or as sprites, for the two particle tag interfaces
   (src/visual_effects_particle_interfaces.cpp). */

#ifndef PARTICLE_RENDER_PASSES_H
#define PARTICLE_RENDER_PASSES_H

/* the start of a particle or particle model tag (include/particle_tag_views.h) */
struct s_interface_definition;

/* system and location are the addresses of an s_particle_system_datum and an s_particle_location_datum. tag_index is that
   of the particle. */
void __stdcall particle_render_model_pass(
	s_interface_definition *definition, long system, long location,
	long stage, long pass);
void __stdcall particle_render_sprite_pass(
	s_interface_definition *definition, long system, long location,
	long tag_index, long stage, long pass);

#endif
