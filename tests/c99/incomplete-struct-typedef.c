/* typedef to incomplete struct, then complete - musl FILE pattern */
typedef struct S FILE;
struct S {
	unsigned flags;
	void *p;
};
static FILE f;
int main(void)
{
	f.flags = 1;
	f.p = 0;
	return sizeof(FILE) >= 8 && f.flags == 1 ? 0 : 1;
}
