/* sizeof of an inline-defined struct type (musl getservbyname_r's ALIGN). */
int main(void){ return (int)(sizeof(struct { char a; char *b; }) - sizeof(char *)) == 8 ? 0 : 1; }
