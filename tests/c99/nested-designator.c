struct in{int f; int a;}; struct S{struct in a; struct in b; int x;};
int main(void){
	struct S s = { .a.f = 1, .b.a = 5, .x = 2 };
	return (s.a.f == 1 && s.a.a == 0 && s.b.a == 5 && s.b.f == 0 && s.x == 2) ? 0 : 1;
}
