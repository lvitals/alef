/* Must be rejected: the expression is not a constant. */
int main(void){ int n = 1; _Static_assert(n, "not constant"); return 0; }
