/* sizeof of a run-time array type: sizeof(struct T[n+1]) (musl if_nameindex). */
struct T { int a; char b; };
static unsigned long sz(int n){ return sizeof(struct T[n+1]); }
int main(void){ return sz(2) == 3 * sizeof(struct T) && sizeof(struct T[4]) == 4 * sizeof(struct T) ? 0 : 1; }
