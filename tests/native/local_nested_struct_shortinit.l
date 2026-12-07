/* A short local initializer must give each nested struct member its own
 * independent lvalue chain.  Typechecking rewrites ODOT nodes in place; a
 * shallowly shared `s.when` made the second Timespec field become the bogus
 * access `s.when.when` (the failure exposed by vix's `struct stat = {0}`). */
extern void exit(int);

typedef struct {
	long sec;
	long nsec;
} Timespec;

typedef struct {
	int fd;
	Timespec when;
	int mode;
} State;

void main(void)
{
	State s = {0};
	int r;

	r = 0;
	if(s.fd == 0)
		r = r + 1;
	if(s.when.sec == 0)
		r = r + 2;
	if(s.when.nsec == 0)
		r = r + 4;
	if(s.mode == 0)
		r = r + 8;
	exit(r);
}
