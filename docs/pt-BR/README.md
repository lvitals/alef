# Documentação da toolchain Alef (português do Brasil)

*[Read in English](../en/README.md)*

A documentação está organizada pelo que você quer fazer.

## Comece aqui

| | |
|---|---|
| [Primeiros passos](getting-started.md) | construir, testar, compilar seus primeiros programas para Linux, RISC-V e um Z80 |
| [Tour pelo repositório](repository-tour.md) | cada pasta, o que ela guarda, e um glossário de nomes parecidos |

## Aprender

| | |
|---|---|
| [O livro](book/README.md) | como o compilador funciona, capítulo por capítulo, do lexer ao linker |
| [Guia de estudo](study-guide.md) | um curso de compiladores ligado ao livro e ao código, com exercícios e um cronograma de 14 semanas |
| [Guia do usuário](language/users-guide.md) | a linguagem Alef, por exemplos |
| [Manual de referência](language/reference-manual.md) | a linguagem Alef, com precisão |
| [Visão geral do C99](language/c99-overview.md) | uma lista de verificação de tudo o que o C99 define |

## Usar

| | |
|---|---|
| [Usar o `alefc` como seu compilador C](using-alefc.md) | make, autotools e CMake; estático e dinâmico; UBSan |
| [Builds bare metal](design/bare-metal.md) | firmware e imagens de ROM: produtos, placas, mapas de memória |
| [Testes](testing.md) | executar as suítes, ler falhas, acrescentar testes |

## Notas de design

| | |
|---|---|
| [Alvos e empacotamento](design/targets-and-packaging.md) | arquitetura, ABI, plataforma, produto, placa: como um alvo é montado |
| [A família Z80](design/z80-family-cpus.md) | 8080, Z80, Z180, eZ80, R800 e Z280 como seis arquiteturas |
| [Entrada de objetos ELF](design/elf-object-input.md) | linkar objetos produzidos por outros compiladores |

## Estado

| | |
|---|---|
| [Estado do projeto e roadmap](project-status.md) | o que funciona, o que está em aberto, o que vem a seguir |

Manuais e especificações de terceiros estão em [`../reference/`](../reference/README.md)
(em inglês). As páginas de manual estão em [`../../man/`](../../man/).
