/* Must be rejected: two compatible association types. */
int main(void){ return _Generic(0, int: 1, signed int: 2); }
