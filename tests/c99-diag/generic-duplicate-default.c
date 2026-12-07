/* Must be rejected: two default associations. */
int main(void){ return _Generic(0, int: 1, default: 2, default: 3); }
