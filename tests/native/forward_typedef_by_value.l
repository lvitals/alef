/* A typedef of an incomplete struct must acquire the completed tag's
 * layout when it is subsequently used as a by-value member.  musl's
 * stack_t/sigaltstack and ucontext_t exercise this exact C idiom. */
extern void exit(int);

typedef struct S ST;
struct S { int x; };
struct U { ST s; };

void main(void)
{
	struct U u;
	u.s.x = 42;
	if(u.s.x != 42)
		exit(1);
	exit(0);
}
