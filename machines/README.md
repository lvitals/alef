# Machines (`machines/`)

This folder describes concrete machines for the bare-metal and CP/M
products. It holds two kinds of file, side by side:

| File | What it says | Read by |
|---|---|---|
| `<name>.board` | a **board**: which product (target) the machine runs and which memory map it uses | the driver, `alefc` |
| `<name>.mem` | a **memory map** (layout): where code, data and the stack live — ROM, RAM, fill | the linker, `alef-ld` |

A board never adds a compiler back-end; it only combines things that
already exist: a product from `products/*.mk` and a memory map from this
folder.

```
# machines/z80-romram.board
target z80-bare          # a product from products/*.mk
script z80-romram.mem    # a memory map, found next to the board file
```

```sh
alefc --board=z80-romram -o fw.bin main.l exit.s   # exit.s: the program's own exit
```

A memory map can also be used without a board:

```sh
alefc --target=z80-bare --script=machines/z80-romram.mem -o fw.bin main.l exit.s
```

The driver looks for `<name>.board` in `ALEF_BOARDDIR`, `ALEF_ROOT/machines`,
the tree next to `ALEFINC`, `../machines` beside the `alefc` executable, and
`machines/` in the current directory. A board's `script` is resolved relative
to the board file first.

The vocabulary — architecture, target, product, board, layout — is explained
in the [repository tour](../docs/en/repository-tour.md#3-words-that-look-alike);
memory maps in [Bare-metal builds](../docs/en/design/bare-metal.md).
