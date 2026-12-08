# Precificação de opções por Monte Carlo com MPI

Versão sequencial e versão paralela (MPI) de uma simulação de Monte Carlo em C.

**Grupo:** Rafael e Samuel

A explicação completa (problema, estratégia, metodologia, resultados e discussão)
está em [DOCUMENTACAO.md](DOCUMENTACAO.md) e no `relatorio.pdf`.

## Requisitos

Linux ou WSL com GCC e uma implementação de MPI:

```bash
sudo apt install build-essential mpich      # ou: openmpi-bin libopenmpi-dev
```

O `analisar.py` usa só a biblioteca padrão do Python 3.

## Compilar

```bash
gcc -O2 -Wall -o mc_sequencial mc_sequencial.c -lm
mpicc -O2 -Wall -o mc_mpi mc_mpi.c -lm
```

## Executar

O argumento é o número de trajetórias (padrão: 1 milhão).

```bash
./mc_sequencial 1000000
mpirun -np 6 ./mc_mpi 1000000
```

Com Open MPI, para usar mais processos que núcleos físicos:
`mpirun --use-hwthread-cpus -np 12 ./mc_mpi 1000000` (ou `--oversubscribe`).

Exemplo de saída:

```
versao=mpi procs=6 trajetorias=1000000 passos=252
  call europeia : 10.439517  +- 0.028827 (IC95%)   Black-Scholes = 10.450584   erro = -0.011066 (-0.75 erros-padrao)
  call asiatica : 5.768711  +- 0.015656 (IC95%)
  tempo         : 1.0009 s
  calculo/proc  : min 0.9546 s  max 1.0008 s  (comunicacao+espera ~ 0.0000 s)
```

## Benchmark e análise

```bash
./benchmark.sh          # 3 tamanhos × p = 1, 2, 4, 6, 8, 12 × 5 repetições (~8 min) → resultados.csv
python3 analisar.py     # gera tabelas.md, graficos/*.svg e web/dados.js
```

Para ir mais rápido: `REPS=3 ./benchmark.sh`. Também dá para mudar os tamanhos e
os processos: `TAMANHOS="250000 1000000" PROCS="1 2 4" ./benchmark.sh`.

## Painel de resultados

Abra `web/index.html` no navegador (no WSL: `explorer.exe web/index.html`).
Depois de rodar o benchmark de novo, rode `python3 analisar.py` e recarregue a página.
