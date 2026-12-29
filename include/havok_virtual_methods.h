/* Methods that the PC version adds to the tables of virtual functions of some Havok classes.

   The original's tables have these entries too. The matching build leaves them out, because its code names a table only
   to store its address in a new object. In the PC version the physics world calls through the tables, so each entry has
   to be there, and in the original's order. */

#ifndef HAVOK_VIRTUAL_METHODS_H
#define HAVOK_VIRTUAL_METHODS_H

#if GAME_BUILD

/* Declares the queries for a shape's kind, bounds, reach in a direction, ray hits and vertices.
   Tags are the game's stored asset definitions. A sphere or capsule made at run time has the layout of the
   same shape in the tags, c_physics_sphere_shape or c_physics_capsule_shape. It forwards these queries to
   the methods of that class. The forwarding is in havok_shape_method_bodies.h.
   cast_ray tests a segment and writes the hit fraction and local normal on a hit.
   collect_hit reports the hit to the collector with the body's shape key and the normal in world space.
   get_descriptor gives the vertex count, the stride in bytes and whether the caller supplies the buffer.
   vertex_limit limits how many vertices the closest point search can add from this shape. NONE means no limit.
   get_support writes the vertex farthest in a direction.
   For a capsule, the low 16 bits of the fourth component give the byte offset from the first endpoint.
   gather uses that offset to fetch the endpoint. A sphere ignores the offsets and supplies its center.
   The vertices parameter supplies the one declaration that differs between a sphere and a capsule. */
#define HAVOK_SHAPE_QUERIES(vertices) \
	virtual long shape_kind() const; \
	virtual void get_bounds(struct s_havok_shape_transform const &transform, float tolerance, \
		struct s_havok_shape_bounds &out) const; \
	virtual float reach(__m128 const *direction) const; \
	virtual struct s_havok_sphere_cast_answer cast_ray(struct s_havok_segment const *segment, \
		struct s_havok_sphere_ray_hit *hit) const; \
	virtual void collect_hit(void const *query, struct s_havok_hit_body_view const *body, \
		class c_havok_ray_hit_collector *collector) const; \
	virtual struct s_havok_shape_vertex_layout get_descriptor() const; \
	virtual vertices; \
	virtual void get_support(__m128 const *direction, __m128 *out) const; \
	virtual void gather(unsigned short const *offsets, int count, __m128 *out) const; \
	virtual void get_first_vertex(__m128 *out) const; \
	virtual long vertex_limit() const;

/* These methods precede the shape queries in each table. They handle destruction, names, type information and
   references. copy_name returns the full name length. If the name fills or exceeds the buffer, the copy has no
   terminator. The destructor removes the name from the registry. */
#define HAVOK_NAMED_OBJECT_METHODS(own_class) \
	virtual ~own_class(); \
	virtual unsigned int copy_name(char *buffer, unsigned int size); \
	virtual void set_name(char const *name); \
	virtual void *get_type_descriptor(); \
	virtual void add_referenced_object(dword object);

/* A sphere has one vertex, its center, for every direction and every offset. */
#define HAVOK_SPHERE_METHODS(own_class) \
	HAVOK_NAMED_OBJECT_METHODS(own_class) \
	HAVOK_SHAPE_QUERIES(__m128 *get_vertices(__m128 *out) const)

/* A capsule gives the block with both end points for every index. Its first vertex is the second end point. */
#define HAVOK_CAPSULE_METHODS(own_class) \
	HAVOK_NAMED_OBJECT_METHODS(own_class) \
	HAVOK_SHAPE_QUERIES(long *get_vertex_storage(long unused_index))

/* Supplies the type and shape queries for the temporary capsule that lives on the stack.
   Its base handles the name and removes it on destruction. The delete operator releases storage
   through the Havok allocator with the shape memory tag. */
#define HAVOK_TEMPORARY_CAPSULE_METHODS \
	virtual void *get_type_descriptor(); \
	HAVOK_SHAPE_QUERIES(long *get_vertex_storage(long unused_index)) \
	static void operator delete(void *block) \
	{ \
		g_havok_memory_allocator->release_block((long)block, ((c_sized_reference *)block)->size_and_flags, \
			k_havok_shape_memory_tag); \
	}

/* A transform shape places a child shape. For bounds, it combines the child's placement with the caller's
   transform and asks the child for its bounds. For ray tests, it moves the ray into the child's frame. */
#define HAVOK_TRANSFORM_SHAPE_METHODS(own_class) \
	HAVOK_NAMED_OBJECT_METHODS(own_class) \
	virtual long shape_kind() const; \
	virtual void get_bounds(struct s_extent_transform const *matrix, float tolerance, __m128 *bounds); \
	virtual float reach(__m128 const &direction) const; \
	virtual class c_havok_child_ray_result cast_ray(struct s_havok_child_ray const *ray, \
		struct s_havok_child_ray_hit *hit) const; \
	virtual void collect_hit(struct s_havok_child_ray const *ray, struct s_havok_child_collidable const *body, \
		void *collector) const;

/* Declares the collision filter's name and type methods and ignores requests to add references.
   The game supplies its own destruction method separately. */
#define HAVOK_FILTER_METHODS \
	virtual unsigned int copy_name(char *buffer, unsigned int size); \
	virtual void set_name(char const *name); \
	virtual void *get_type_descriptor(); \
	virtual void add_referenced_object(dword object) {}

/* A volume in which the world looks for overlaps. kind tells a box (0) from a placed shape (1), and get_bounds writes the
   lower and the upper corner. add_body puts a body on the list if the overlap listeners take it. With duplicate checks on,
   one that is there already still reaches the listeners. remove_body tells the listeners whether the body was on the list
   and takes it off once: a box the first of several entries, a placed shape the last. A placed shape passes over bodies
   without a shape. When the world rechecks overlaps after a filter change, it can call on_overlap_refilter
   between removals and additions. No volume in the game does anything there. */
#define HAVOK_QUERY_VOLUME_METHODS \
	virtual long kind() = 0; \
	virtual void get_bounds(__m128 *out) const = 0; \
	virtual void add_body(void *body, bool check_duplicates) = 0; \
	virtual void remove_body(void *body) = 0; \
	virtual void on_overlap_refilter() {}

/* Adapts the volume's bounds query for calls from the world. The overload passes the address of
   the lower corner to the virtual method. The upper corner follows it in the bounds record. */
#define HAVOK_OVERLAP_VOLUME_METHODS \
	HAVOK_QUERY_VOLUME_METHODS \
	void get_bounds(s_havok_query_volume_bounds *out) { get_bounds(&out->minimum); }

/* Supplies bounds, sweep and overlap queries for a volume with a shape.
   These queries require the volume to belong to a world. set_shape replaces the shape even
   outside a world. It updates overlaps only if the volume belongs to a world.
   get_bounds expands the bounds by the world's tolerance.
   cast_bodies tests the shape from start to the end of the cast. It sends hits to collector and
   contacts at the start to start_collector, if supplied. It updates overlaps for the whole path
   and leaves the volume at start.
   query_closest_points finds where the shape and each overlapping body come closest.
   query_penetrations reports which bodies overlap the shape. Both test the last body first. */
#define HAVOK_PLACED_SHAPE_METHODS \
	virtual void get_bounds(__m128 *out) const { havok_query_shape_get_bounds((s_havok_query_volume_bounds *)out); } \
	virtual void cast_bodies(__m128 const *start, struct s_havok_volume_cast_request const *cast, \
		void *collector, void *start_collector) = 0; \
	virtual void query_closest_points(long collector) = 0; \
	virtual void query_penetrations(long collector) = 0; \
	virtual void set_shape(c_havok_query_volume_shape *shape) = 0;

/* Declares the methods an agent uses to test two bodies for overlap, find their closest points,
   cast a against b and update their contacts. The optional start_collector receives contacts at the
   start of the cast. cleanup releases the agent's contacts. is_swapped writes true if the agent takes
   the bodies in reverse order. update_filter handles a change to the collision filter.
   Agents in other files override these methods, so the parameter types must stay as they are. */
#define HAVOK_AGENT_METHODS \
	virtual void get_penetrations(void const *a, void const *b, void const *input, void *collector); \
	virtual void get_closest_points(void const *a, void const *b, void const *input, void *collector); \
	virtual void linear_cast(void const *a, void const *b, void const *input, void *collector, void *start_collector); \
	virtual void process_collision(void const *a, void const *b, void const *input, \
		struct s_havok_collision_output *output); \
	virtual void cleanup(); \
	virtual void is_swapped(bool *result); \
	virtual void update_filter(struct s_havok_tree_body_view const *a, struct s_havok_tree_type_view **b, \
		struct s_havok_tree_filter_context const *context);

/* Defines the agent methods above using the operations supplied by the caller.
   is_swapped always writes false because these agents take the bodies in the given order. */
#define DEFINE_HAVOK_AGENT_METHODS(own_class, penetrations, closest_points, cast, contacts, give_back, new_filter) \
	void own_class::get_penetrations(void const *a, void const *b, void const *input, void *collector) { penetrations; } \
	void own_class::get_closest_points(void const *a, void const *b, void const *input, void *collector) { closest_points; } \
	void own_class::linear_cast(void const *a, void const *b, void const *input, void *collector, void *start_collector) \
	{ \
		cast; \
	} \
	void own_class::process_collision(void const *a, void const *b, void const *input, s_havok_collision_output *output) \
	{ \
		contacts; \
	} \
	void own_class::cleanup() { give_back; } \
	void own_class::is_swapped(bool *result) { *result = false; } \
	void own_class::update_filter(s_havok_tree_body_view const *a, s_havok_tree_type_view **b, \
		s_havok_tree_filter_context const *context) \
	{ \
		new_filter; \
	}

#else

#define HAVOK_SPHERE_METHODS(own_class)
#define HAVOK_CAPSULE_METHODS(own_class)
#define HAVOK_TEMPORARY_CAPSULE_METHODS
#define HAVOK_TRANSFORM_SHAPE_METHODS(own_class)
#define HAVOK_FILTER_METHODS
#define HAVOK_QUERY_VOLUME_METHODS
#define HAVOK_OVERLAP_VOLUME_METHODS
#define HAVOK_PLACED_SHAPE_METHODS
#define HAVOK_AGENT_METHODS
#define DEFINE_HAVOK_AGENT_METHODS(own_class, penetrations, closest_points, cast, contacts, give_back, new_filter)

#endif

#endif
