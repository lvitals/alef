/*
 * const on a pointer to an incomplete tag must survive tag completion.
 * Musl's locale_t path: opaque map pointer members, then the body.
 */
struct M;
struct S {
	const struct M *cat[6];
};

struct M {
	int x;
};

static const struct M one = {1};

static const struct M *
__get(int cat, const char *name)
{
	(void)cat;
	(void)name;
	return &one;
}

struct S default_locale;

int
main(void)
{
	const struct M *lm;

	lm = __get(0, "");
	default_locale.cat[0] = lm;
	default_locale.cat[1] = __get(1, "");
	return default_locale.cat[0] == &one ? 0 : 1;
}
