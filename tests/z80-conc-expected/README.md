Expected output of tests/z80-conc.list programs where the Z80 family's
16-bit int changes what the program prints:

  21_become.out           count(10000000, 0): 10000000 is -27008 in 16
                          bits, so become runs 38528 times and returns it.
