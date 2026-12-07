/* See staticname_a.l - the real definitions, matching lua/liolib.c's
 * own f_seek()/f_setvbuf() shape exactly: two functions, each with a
 * `static` local `mode[]` (int) AND `modenames[]` (char*) of the SAME
 * bare name as the OTHER function's own, genuinely different content. */
int mystrcmp(char *a, char *b)
{
	while(*a && *a == *b) {
		a++;
		b++;
	}
	return *a - *b;
}

int checkoption(char *name, char **lst)
{
	int i;

	for(i = 0; lst[i]; i++)
		if(mystrcmp(lst[i], name) == 0)
			return i;
	return -1;
}

int f_seek(char *whence)
{
	static int mode[] = {1, 2, 3};
	static char *modenames[] = {"set", "cur", "end", 0};
	int op;

	op = checkoption(whence, modenames);
	return mode[op];
}

int f_setvbuf(char *m)
{
	static int mode[] = {40, 50, 60};
	static char *modenames[] = {"no", "full", "line", 0};
	int op;

	op = checkoption(m, modenames);
	return mode[op];
}
