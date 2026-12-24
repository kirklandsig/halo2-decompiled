#ifndef PARTICLE_RENDER_PASSES_H
#define PARTICLE_RENDER_PASSES_H

/* the definition data a c_*_interface wraps (pointed to by +8) */
struct s_interface_definition;

/* not decompiled yet: the definition arrives in eax, the rest on the stack */
void __stdcall particle_render_model_pass(s_interface_definition *data, long a, long b, long c, long d);
void __stdcall particle_render_sprite_pass(s_interface_definition *data, long a, long b, long index, long c, long d);

#endif
