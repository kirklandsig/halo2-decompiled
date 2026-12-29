/* port/graphics/graphics_combiners_eight_list.h: a draw's program for eight
   pixels as a list of steps, for where no machine code is written. PORT_W(steps)
   in graphics_pixel_lanes.h runs it. A part of graphics_combiners_eight.c.

   Two records are called steps. A struct port_mix_step makes one value of
   the program or stores one part of the color. A struct port_mix_do is an
   instruction in the list. One instruction can cover two steps of the
   program. */

#define PORT_MIX_DO_MOST 400

/* the list while it is written */
struct port_mix_list
{
	struct port_mix *m;
	struct port_mix_do *at, *end;
	unsigned long long lent;     /* the places of the numbers put there for one step */
};

/* Reserve one instruction after its operands, or fail the program if the list is full. */
static inline __attribute__((always_inline)) struct port_mix_do *port_mix_reserve(struct port_mix_list *list)
{
	if (list->at == list->end)
	{
		list->m->failed = 1;
		return NULL;
	}
	return list->at++;
}

/* Start an instruction with all fields except work cleared, or return NULL if the list is full. */
static struct port_mix_do *port_mix_do(struct port_mix_list *list, int work)
{
	struct port_mix_do *step = port_mix_reserve(list);
	if (!step)
		return NULL;
	memset(step, 0, sizeof(*step));
	step->work = (unsigned short)work;
	return step;
}

/* Returns the number of the vector that holds value AT, counted from the span's
   registers on. For a constant it first takes a free slot and appends an instruction
   that puts the constant there. The slot is noted in lent and serves this step only.
   For a constant, a full list sets m->failed and the function returns zero. */
static unsigned short port_mix_vector(struct port_mix_list *list, int at)
{
	struct port_mix_value const *v = &list->m->v[at];
	struct port_mix_do *step;
	int place;
	if (v->op == PORT_MIX_INPUT)
		return (unsigned short)v->home;
	if (v->op != PORT_MIX_NUMBER)
		return (unsigned short)(PORT_WIDE_REGISTERS + v->home);
	place = port_mix_keep(list->m);
	list->lent |= 1ull << place;
	step = port_mix_do(list, PORT_DO_NUMBER);
	if (!step)
		return 0;
	step->number = v->number;
	return step->into = (unsigned short)(PORT_WIDE_REGISTERS + place);
}

/* whether step I's value is read just once, by the next step, and that one makes a
   value by OP */
static int port_mix_leads_to(struct port_mix const *m, int i, int op)
{
	struct port_mix_step const *step = &m->steps[i], *next = step + 1;
	int operand_indices[3], operands, k, reads = 0;
	if (step->part >= 0 || i + 1 == m->step_count || next->part >= 0 || m->v[next->value].op != op ||
		m->v[step->value].next != i + 1)
		return 0;
	operands = port_mix_operands(m, next, operand_indices);
	for (k = 0; k < operands; k++)
		if (operand_indices[k] == step->value)
		{
			if (next->after[k] != PORT_MIX_NEVER)
				return 0;
			reads++;
		}
	return reads == 1;
}

/* Select a single instruction and locate its operands before considering a pair. */
static inline __attribute__((always_inline)) void port_mix_select_work(struct port_mix_list *list,
	struct port_mix_value const *v, struct port_mix_do *made)
{
	struct port_mix *m = list->m;
	int const first_number = m->v[v->a].op == PORT_MIX_NUMBER, second_number = m->v[v->b].op == PORT_MIX_NUMBER;
	switch (v->op)
	{
	case PORT_MIX_ADD:
	case PORT_MIX_MUL:
		if (v->op == PORT_MIX_ADD)
			made->work = second_number ? PORT_DO_ADD_NUMBER : PORT_DO_ADD;
		else
			made->work = second_number ? PORT_DO_MUL_NUMBER : PORT_DO_MUL;
		made->a = port_mix_vector(list, v->a);
		if (second_number)
			made->number = m->v[v->b].number;
		else
			made->b = port_mix_vector(list, v->b);
		break;
	case PORT_MIX_SUB:
		made->work = first_number ? PORT_DO_NUMBER_SUB : PORT_DO_SUB;
		made->a = port_mix_vector(list, first_number ? v->b : v->a);
		if (first_number)
			made->number = m->v[v->a].number;
		else
			made->b = port_mix_vector(list, v->b);
		break;
	case PORT_MIX_LEAST:
	case PORT_MIX_MOST:
		/* (the bound is the first of the two) */
		made->work = v->op == PORT_MIX_LEAST ? PORT_DO_LEAST : PORT_DO_MOST;
		made->a = port_mix_vector(list, v->b);
		made->number = m->v[v->a].number;
		break;
	case PORT_MIX_BIT:
		made->work = PORT_DO_BIT;
		made->a = port_mix_vector(list, v->a);
		made->number = m->v[v->b].number;
		break;
	default:
		made->work = PORT_DO_PICK;
		made->a = port_mix_vector(list, v->a);
		made->b = port_mix_vector(list, v->b);
		made->c = port_mix_vector(list, v->c);
		break;
	}
}

/* Take the next step into this multiplication if it is an addition and the only reader of the product. The multiplier and
   what is added have to be both constants or both vectors. Returns 1 if the instruction now covers the next step too. */
static inline __attribute__((always_inline)) int port_mix_pair_add(struct port_mix_list *list,
	int i, struct port_mix_do *made)
{
	struct port_mix *m = list->m;
	struct port_mix_step const *step = &m->steps[i];
	struct port_mix_value const *sum;
	int const number = made->work == PORT_DO_MUL_NUMBER;
	int addend;
	if (!port_mix_leads_to(m, i, PORT_MIX_ADD))
		return 0;
	sum = &m->v[step[1].value];
	addend = sum->a == step->value ? sum->b : sum->a;
	if (number != (m->v[addend].op == PORT_MIX_NUMBER))
		return 0;
	made->work = number ? PORT_DO_MUL_ADD_NUMBER : PORT_DO_MUL_ADD;
	if (number)
		made->second = m->v[addend].number;
	else
		made->c = port_mix_vector(list, addend);
	return 1;
}

/* Take the next step into this upper bound if it is a lower bound and the only reader of the result. Returns 1 if the
   instruction now covers the next step too. */
static inline __attribute__((always_inline)) int port_mix_pair_bounds(struct port_mix const *m,
	int i, struct port_mix_do *made)
{
	struct port_mix_value const *lower;
	if (!port_mix_leads_to(m, i, PORT_MIX_MOST))
		return 0;
	lower = &m->v[m->steps[i + 1].value];
	made->work = PORT_DO_BOUNDS;
	made->second = m->v[lower->a].number;
	return 1;
}

/* Free the slots of inputs that this step reads for the last time. */
static inline __attribute__((always_inline)) void port_mix_release_inputs(struct port_mix *m,
	struct port_mix_step const *step)
{
	int operand_indices[3], operands = port_mix_operands(m, step, operand_indices);
	port_mix_let_go(m, step, operand_indices, operands);
}

/* Take a slot for the result of an instruction that covers COUNT steps from step I on, and return the number of the vector
   there. The result is the last step's. First the slots of inputs that no later step reads are freed, and those of the
   constants put in vectors for this instruction, so the result may take one of these. */
static inline __attribute__((always_inline)) unsigned short port_mix_reuse_slots(struct port_mix_list *list, int i, int count)
{
	struct port_mix *m = list->m;
	struct port_mix_value *result = &m->v[m->steps[i + count - 1].value];
	port_mix_release_inputs(m, &m->steps[i]);
	if (count == 2)
		port_mix_release_inputs(m, &m->steps[i + 1]);
	m->kept &= ~list->lent;
	result->home = (short)port_mix_keep(m);
	return (unsigned short)(PORT_WIDE_REGISTERS + result->home);
}

/* Append the instruction for step I after any instructions that load its constants into vectors.
   Combine it with the next step if possible. It produces the value of the last step it covers.
   Return the number of steps covered (1 or 2). */
static int port_mix_list_value(struct port_mix_list *list, int i)
{
	struct port_mix *m = list->m;
	struct port_mix_value const *v = &m->v[m->steps[i].value];
	struct port_mix_do made, *step;
	int count = 1;
	memset(&made, 0, sizeof(made));
	port_mix_select_work(list, v, &made);
	if (v->op == PORT_MIX_MUL)
		count += port_mix_pair_add(list, i, &made);
	else if (v->op == PORT_MIX_LEAST)
		count += port_mix_pair_bounds(m, i, &made);
	made.into = port_mix_reuse_slots(list, i, count);
	step = port_mix_reserve(list);
	if (step)
		*step = made;
	return count;
}

/* Writes the program's steps in order into STEPS as a list of instructions that ends
   with PORT_DO_END. Returns the bytes used, or 0 when the list or the kept slots have
   no room. */
static unsigned port_mix_write_list(struct port_mix *m, struct port_mix_do *steps, size_t bytes)
{
	struct port_mix_list list = { m, steps, steps + bytes / sizeof(*steps), 0 };
	int i = 0;
	while (i < m->step_count && !m->failed)
	{
		struct port_mix_step const *step = &m->steps[i];
		list.lent = 0;
		if (step->part < 0)
			i += port_mix_list_value(&list, i);
		else
		{
			unsigned short const from = port_mix_vector(&list, step->value);
			struct port_mix_do *out = port_mix_do(&list, PORT_DO_OUT);
			if (!out)
				return 0;
			out->a = from;
			out->into = (unsigned short)step->part;
			port_mix_release_inputs(m, step);
			m->kept &= ~list.lent;
			i++;
		}
	}
	port_mix_do(&list, PORT_DO_END);
	return m->failed ? 0 : (unsigned)((size_t)(list.at - steps) * sizeof(*steps));
}

/* Each plan has its own instruction list. port_plan_place selects the
   list by the same index as the machine code region. The pool's plans
   come first. The last list serves a draw outside the queue. */
static struct port_mix_do port_mix_lists[PORT_PLAN_POOL + 1][PORT_MIX_DO_MOST];
