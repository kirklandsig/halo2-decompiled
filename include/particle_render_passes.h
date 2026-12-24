/* Draws the particles of one location as models or as sprites, for the two particle tag interfaces
   (src/visual_effects_particle_interfaces.cpp). */

#ifndef PARTICLE_RENDER_PASSES_H
#define PARTICLE_RENDER_PASSES_H

/* the start of a particle or particle model tag (include/particle_tag_views.h) */
struct s_interface_definition;

/* a is the particle system and b its location, both addresses held in a long; index is the particle tag. The
   last two parameters choose the shader pass: the stage, then the pass within it. */
void __stdcall particle_render_model_pass(s_interface_definition *data, long a, long b, long c, long d);
void __stdcall particle_render_sprite_pass(s_interface_definition *data, long a, long b, long index, long c, long d);

#endif
