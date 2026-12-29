/* How many nodes of a model are drawn. A level can have a model whose drawn form has more nodes than the model itself
   says. The console makes room for the model's own number and writes the others over the rest of the object. The PC
   version makes room for all of them (object_new_from_placement). */

#ifndef DRAWN_NODE_COUNT_H
#define DRAWN_NODE_COUNT_H

#include "port_differences.h"

#if GAME_BUILD

#include "effects.h"
#include "model_tag.h"
#include "render_model_tag.h"

/* Returns node_count, or the number of nodes that are drawn if that is higher. */
inline long node_count_with_drawn_nodes(s_model_tag_view const *model, long node_count)
{
	if (model->render_model_index == NONE)
		return node_count;
	long drawn_count = TAG_GET(s_render_model_tag_view, model->render_model_index)->node_count;
	return drawn_count > node_count ? drawn_count : node_count;
}

#endif

#endif
