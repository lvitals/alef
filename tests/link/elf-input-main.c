int foreign(int);
int from_alef_aligned(unsigned long address, unsigned long alignment)
{
    return address % alignment == 0;
}
int from_alef(int n) { return n * 3; }
int main(void) { return foreign(12) != 42; }
