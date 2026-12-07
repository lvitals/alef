int foo(int x){ return x+1; }
extern __typeof(foo) bar __attribute__((__weak__, __alias__("foo")));
int main(void){ return bar(41)==42 ? 0 : 1; }
