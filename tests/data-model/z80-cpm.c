char check_char[sizeof(char) == 1 ? 1 : -1];
char check_short[sizeof(short) == 2 ? 1 : -1];
char check_int[sizeof(int) == 2 ? 1 : -1];
char check_pointer[sizeof(char *) == 2 ? 1 : -1];
char check_lint[sizeof(long long) == 8 ? 1 : -1];
char check_ldbl[sizeof(long double) == sizeof(double) ? 1 : -1];

/* sizeof/_Alignof are size_t: unsigned, pointer-wide */
int check_obj;
char check_sizeof_unsigned[sizeof(char) - 2 > 0 ? 1 : -1];
char check_sizeof_expr_unsigned[sizeof check_obj - 64 > 0 ? 1 : -1];
char check_alignof_unsigned[_Alignof(char) - 2 > 0 ? 1 : -1];
char check_sizeof_wrap[sizeof(char) - 2 == 65535U ? 1 : -1];
char check_sizeof_width[sizeof(sizeof(int)) == sizeof(char *) ? 1 : -1];

int main(void) { return 0; }
