/* table+N / init+1 as global pointer init - musl ctype/random */
static const unsigned short table[4] = {10, 20, 30, 40};
static const unsigned short *const ptable = table + 2;
static unsigned init[] = {0, 11, 22, 33};
static unsigned *x = init + 1;
int main(void)
{
	return *ptable == 30 && *x == 11 ? 0 : 1;
}
