/*
 * Forced into every C/Alef compile by alef-cc (`-include`), before the
 * first line of the source.
 *
 * The host cpp (GCC 14+) has __has_extension and __has_feature as
 * builtins, and `__has_extension(c_atomic)` answers true even after
 * -U__GNUC__: code then picks __atomic_load_n / __atomic_store_n, which
 * this frontend does not provide. Both answer 0 here, so sources take
 * their portable path.
 *
 * This is done in a header, not with -D on the command line: GCC 14
 * warns on every compile when a builtin macro is redefined or undefined
 * from the command line ("__has_feature" redefined), and
 * -Wno-builtin-macro-redefined only silences it from GCC 15 on. GCC does
 * not warn inside a system header, which the pragma makes this one.
 */
#pragma GCC system_header

#undef __has_extension
#undef __has_feature
#define __has_extension(x) 0
#define __has_feature(x) 0
