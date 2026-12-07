/* Block-scoped function prototype (`extern T name(args);` inside a
 * function body). nlstmnt must accept the same shape as file-scope
 * `tname vardecl '(' arglist ')' ';'`. */
typedef struct State State;

static int plugin_open(State *s)
{
	(void)s;
	return 1;
}

static int (*holder)(State *);

static void init(State *s)
{
	extern int plugin_open(State *s);
	holder = plugin_open;
	(void)s;
}

int main(void)
{
	init(0);
	return holder && holder(0) == 1 ? 0 : 1;
}
