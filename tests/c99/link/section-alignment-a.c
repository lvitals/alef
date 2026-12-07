/* Odd-sized sections must not misalign the next object's variables. */
char writable_prefix[] = "ab";
const char readonly_prefix[] = "cd";
int check_alignment(void);
int main(void)
{
    return writable_prefix[0] != 'a' || readonly_prefix[0] != 'c' ||
        check_alignment();
}
