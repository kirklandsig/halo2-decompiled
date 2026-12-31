/* Replay shortest paths first. Each test supplies the steps, restores the
   start before replay and checks recovery after taking its state key. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { max_steps = 12, max_states = 32768 };
struct path {
	unsigned char steps[max_steps];
	int length;
};

static int search(const char *const names[], int choices, int depth,
	const char *(*replay)(struct path, unsigned *))
{
	static struct path queue[max_states];
	static unsigned char seen[max_states];
	memset(seen, 0, sizeof seen);
	int head = 0, tail = 0, tried = 0, action = 0;
	struct path next = {0};
	if (depth > max_steps || choices < 1 || choices > 256)
		abort();
	for (;;)
	{
		unsigned key = max_states;
		const char *fault = replay(next, &key);
		tried++;
		if (fault)
		{
			printf("%s after", fault);
			for (int k = 0; k < next.length; k++)
				printf(" %s", names[next.steps[k]]);
			puts("");
			return 1;
		}
		if (key >= max_states)
			abort();
		if (next.length < depth && !seen[key])
		{
			seen[key] = 1;
			queue[tail++] = next;
		}
		/* Each queued path is the shortest way to its state. Try each
		   next step once, even if the result is a state we know. */
		if (head == tail)
			break;
		next = queue[head];
		next.steps[next.length++] = action++;
		if (action == choices)
		{
			action = 0;
			head++;
		}
	}
	printf("PASS %d paths through %d steps, %d states expanded\n", tried, depth, tail);
	return 0;
}
