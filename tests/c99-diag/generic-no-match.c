/* Must be rejected: no association matches and there is no default. */
int main(void){ return _Generic(0.0, int: 1, char*: 2); }
