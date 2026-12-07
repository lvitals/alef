# Grammar coverage programs

One small Alef program per production of the reference manual's yacc
grammar (`docs/en/language/reference-manual.md`, section 8) that `samples/` doesn't
already exercise: guarded caselists (`switch`/`typeof`/`alt` `!{`),
`private`, `...` used as a pointer, nested tuple constructors, tuple
return types, initializer designators, function-pointer declarators and
casts, named `rescue`, `check ..., "msg"`, `proc`/`task` lists, and so
on. Each file's header names the production it covers.

Every program runs through both backends and must print exactly
`expected/<name>.out`:

- `make test-syntax`: the default pipeline (alefc to C99, cc, libalef),
  the same check `make test-samples` does for `samples/`;
- `make test-native-samples`: `alefc -6`, through the `syntax/<name>`
  entries of `tests/native-samples.list`.

A new case goes in as `<name>.l` plus `expected/<name>.out`, and a
`syntax/<name>` line in `tests/native-samples.list`.
