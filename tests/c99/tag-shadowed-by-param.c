struct tm{int a; int b;};
int f(struct tm *tm){ struct tm new; new.a = tm->a; new.b = tm->b + 1; return new.a + new.b; }
int main(void){ struct tm t; t.a = 3; t.b = 4; return f(&t) == 8 ? 0 : 1; }
