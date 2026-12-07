typedef int Callback(int);

static Callback callback;

int main(void)
{
	Callback *selected = callback;
	__asm__("" : "+r"((selected)) : : "memory");
	return selected(0);
}

static int callback(int value)
{
	return value;
}
