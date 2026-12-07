/* C99 `for (Type *var = init; cond; incr)`: the for-init declaration
 * rule must apply `withqual()` from `sclass` the same way ordinary
 * statement-level `sclass xtname vardecllist` does. Without it,
 * `const`/`volatile` on the loop variable are dropped, and later
 * uses against `const`-qualified parameters falsely diagnose
 * "assignment discards qualifiers". */
typedef struct { const char *name; } Item;

static const Item items[] = {
	{ "a" },
	{ "b" },
	{ 0 },
};

static int seen;

static int use(const void *p)
{
	seen++;
	return p != 0;
}

int main(void)
{
	int ok = 1;

	for(const Item *it = items; it && it->name; it++) {
		if(!use(it))
			ok = 0;
		if(!use(it->name))
			ok = 0;
	}
	if(seen != 4)
		ok = 0;
	return ok ? 0 : 1;
}
