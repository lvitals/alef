# Testes: um guia prático

O [Capítulo 14 do livro](book/14-validation.md) explica *por que* os testes
são organizados como são. Esta página é a companheira prática: como
executá-los, como ler uma falha e como acrescentar um teste seu.

## Executar os testes

```sh
make -j$(nproc) test          # tudo; deve terminar sem nenhuma linha FAIL
make test-samples             # uma suíte
make test-native test-c99     # várias suítes
```

Uma verificação aprovada imprime `ok: <nome>`; uma reprovada imprime
`FAIL…: <nome>` com o motivo, e o `make` para com status diferente de zero.
Testes que devem ser recusados imprimem `ok (rejected): <nome>`.

As suítes que precisam de um emulador o encontram pelo nome ou por uma
variável:

| Variável | Padrão | Usada por |
|---|---|---|
| `QEMU_RISCV64` | `qemu-riscv64` | `test-riscv64-native`, `test-bare` (pulados na ausência) |
| `QEMU_X86_64` | `qemu-x86_64` | `test-bare` |
| `CPM` | `build/cpm` | as suítes da família Z80 |
| `ALEF_TARGETS` | `all` | seleciona os produtos e, portanto, as suítes |

Verificações demoradas são alvos separados, nunca parte de `make test`:

| Alvo | O que faz |
|---|---|
| `make fuzz FUZZ_SEED=1 FUZZ_N=5000` | fuzzing diferencial contra o `gcc` |
| `make soak SOAK_SECONDS=3600` | executa um servidor sob carga pelo tempo dado |
| `make valgrind` | executa as suítes de link sob o Valgrind |
| `make coverage` | constrói com `gcov` e informa a cobertura por arquivo |
| `make measure-code-size`, `make measure-speed` | medições de tamanho de código e de velocidade |

## As suítes num relance

| Pasta | Tipo de teste | O resultado esperado é… |
|---|---|---|
| `tests/unit/test_*.c` | testes unitários de um arquivo do compilador | embutido no programa de teste |
| `tests/ir/` | dumps dourados da IR | o dump guardado |
| `tests/multi-unit/` | um programa dividido em vários arquivos `.l` | a saída do programa linkado |
| `samples/` | um programa por recurso de Alef | `samples/expected/<nome>.out` (stdout) |
| `tests/syntax/` | toda produção da gramática | compila e executa |
| `tests/native/` | programas do back-end nativo | `tests/native/expected/<nome>.exit` (status de saída) |
| `tests/c99/` | recursos da linguagem C | o programa sai com status 0 |
| `tests/c99-diag/`, `tests/native-diag/`, `tests/cback-diag/` | programas inválidos | o compilador deve recusá-los (sem travar) |
| `tests/asm/`, `tests/objmode/`, `tests/link/` | assembler, objetos, linker | por teste |
| `tests/tab2c/` | tabelas com um erro cada (`bad/`), tabelas corretas (`good/`) | o diagnóstico da primeira linha; aceita |
| `tests/bare/`, `tests/cpus/`, `tests/z80c/` | programas freestanding e da família Z80 | status de saída / saída no console do emulador |
| `tests/conc/`, `tests/stress/` | concorrência | saída, e nenhuma corrida sob o TSan |
| `tests/alef-libc/`, `tests/libm/`, `tests/posix/`, `tests/libc-c/` | a biblioteca C | valores de referência / status de saída |

## Acrescentar um teste

A regra do Capítulo 14: **todo defeito é fechado por um teste que falha sem
a correção.** Escolha a suíte cujo oráculo corresponde ao que você quer
verificar.

**Um programa nativo** — o caso mais comum. Escreva um programa que calcula
algo e o devolve como status de saída (assim ele não precisa de biblioteca de
E/S) e guarde o status esperado:

```sh
cat > tests/native/shift_by_var.l <<'EOF'
/* Deslocamentos por quantidade variável, inclusive 0 e 31. */
extern void exit(int);

int
shl(int x, int n)
{
	return x << n;
}

void
main(void)
{
	if(shl(1, 0) != 1)   exit(1);
	if(shl(1, 31) >= 0)  exit(2);
	if(shl(3, 4) != 48)  exit(3);
	exit(0);
}
EOF
echo 0 > tests/native/expected/shift_by_var.exit
make test-native
```

Devolver *qual* verificação falhou (1, 2, 3 …), em vez de um simples
"falhou", faz a mensagem de falha dizer onde procurar.

**Um recurso de C** — ponha um programa que verifica a si mesmo em
`tests/c99/`; ele deve sair com status 0 quando tudo estiver certo.

**Um programa recusado** — ponha-o em `tests/c99-diag/`; o teste passa
quando o compilador o recusa com um diagnóstico e não trava.

**Um exemplo da linguagem** — acrescente `samples/NN_nome.l` e a sua saída
padrão esperada `samples/expected/NN_nome.out`.

## Ler uma falha

1. Execute de novo só a suíte que falhou.
2. Reproduza à mão com o mesmo comando que o executor usou (os executores em
   `tools/testrun/` imprimem a etapa que falhou).
3. Olhe os estágios intermediários: `alefc -6 -d R -S` para a IR,
   `alefc -6 -S` para o assembly (veja
   [Primeiros passos](getting-started.md#5-olhar-dentro-do-compilador)).
4. Reduza o programa até que cada linha restante seja necessária para falhar.
5. Corrija a causa e guarde o programa reduzido como o novo teste.
