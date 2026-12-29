/* What port/link/loops.py has to find, and what not (check_loops, ../code_lists.py): three
   loops with a path that can repeat forever. It must skip the list walk and the counted loop. */
struct s_port_test_wait { int buffer; bool done; bool asked; };
struct s_port_test_link { s_port_test_link *next; int value; };
s_port_test_wait port_test_wait;
bool port_test_work(void);
void port_test_waits(void)
{
	while (port_test_wait.buffer)
	{
		port_test_wait.asked = true;
		if (port_test_wait.done)
			port_test_work();
	}
}
void port_test_bare_wait(void)
{
	while (!port_test_wait.done)
		;
}
void port_test_endless(int leave)
{
	if (!leave)
	{
		port_test_work();
		for (;;)
			;
	}
}
s_port_test_link *port_test_last(s_port_test_link *link)
{
	while (link->next)
		link = link->next;
	return link;
}
int port_test_sum(int const *values, int count)
{
	int sum = 0;
	for (int i = 0; i < count; i++)
		sum += values[i];
	return sum;
}
