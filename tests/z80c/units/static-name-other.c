/* the other unit of static-name.c: a global buf and count */
char buf[4] = { 5, 6, 7, 8 };

int count(void) { return 20; }
char *otherbuf(void) { return buf; }
int othercount(void) { return count(); }
