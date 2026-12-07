/* Leading const on a function-pointer cast must qualify the return
 * pointee: (const char *(*)(void *))p — same shape as SQLite test1.c. */
typedef struct S S;

int
main(void)
{
	void *p;
	const char *(*xFunc)(S *, int);
	const unsigned char *(*xFuncU)(S *, int);

	p = 0;
	xFunc = (const char *(*)(S *, int))p;
	xFuncU = (const unsigned char *(*)(S *, int))xFunc;
	(void)xFunc;
	(void)xFuncU;
	return 0;
}
