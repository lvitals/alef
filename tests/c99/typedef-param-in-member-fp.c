/* Function-pointer member whose parameter type is a typedef, inside the
 * struct that typedef names (stdio FILE::seek). The member-name demotion
 * for typedef spellings must not fire on parameter types. */
typedef long off_t;
typedef struct FILE FILE;
struct FILE {
	off_t (*seek)(FILE *, off_t, int);
};
static off_t
dummy(FILE *f, off_t o, int w)
{
	(void)f;
	(void)w;
	return o;
}
int
main(void)
{
	struct FILE f;
	f.seek = dummy;
	return f.seek(&f, 7, 0) != 7;
}
