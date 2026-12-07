/* SQLite casts dlsym to a function returning a function pointer. */
static int calls;
static void callback(void) { calls++; }
static void (*lookup(void *context, const char *name))(void)
{
    return context == &calls && name[0] == 'x' ? callback : 0;
}
int main(void)
{
    void (*(*resolve)(void *, const char *))(void);
    void (*result)(void);
    void (*(*original)(void *, const char *))(void) = lookup;
    resolve = (void (*(*)(void *, const char *))(void))original;
    result = resolve(&calls, "x");
    if(result != callback) return 1;
    result();
    return calls != 1 ||
        sizeof(void (*(*)(void *, const char *))(void)) != sizeof(original);
}
