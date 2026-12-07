/* Must be rejected: the assertion is false. */
_Static_assert(sizeof(int) == 8, "int is not eight bytes");
int main(void){ return 0; }
