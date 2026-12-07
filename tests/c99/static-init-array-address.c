extern const unsigned char data[];
const unsigned char *const table[] = { data, &data[1] };
const unsigned char data[] = { 1, 2 };
int main(void){ return table[1][0] == 2 ? 0 : 1; }
