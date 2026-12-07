/* std: c99 */
/* Under strict C99 _Generic (C11) is refused. */
int main(void){ return _Generic(0, int: 0, default: 1); }
