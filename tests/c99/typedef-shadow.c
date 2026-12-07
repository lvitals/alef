/* Local variable shadows a typedef of the same spelling. */
typedef int T;
int main(void)
{
	int T;
	T = 3;
	return T != 3;
}
