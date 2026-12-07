int foo(int x){ return x+1; }
extern __typeof(foo) bar __attribute__((__weak__, __alias__("foo")));
extern int bar(int);
int main(void){ return bar(1) == 101 ? 0 : 1; }
