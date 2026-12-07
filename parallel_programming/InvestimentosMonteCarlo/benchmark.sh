#!/bin/bash
# Roda a versão sequencial e a MPI com vários tamanhos e números de processos,
# repetindo cada configuração REPS vezes. Saída: resultados.csv
#
# Uso: ./benchmark.sh            (padrão: 5 repetições)
#      REPS=3 ./benchmark.sh
set -e
cd "$(dirname "$0")"

REPS=${REPS:-5}
TAMANHOS=${TAMANHOS:-"250000 1000000 4000000"}
PROCS=${PROCS:-"1 2 4 6 8 12"}
SAIDA=resultados.csv

gcc -O2 -Wall -o mc_sequencial mc_sequencial.c -lm
mpicc -O2 -Wall -o mc_mpi mc_mpi.c -lm

echo "versao,procs,trajetorias,tempo,call_europeia,call_asiatica" > "$SAIDA"
for n in $TAMANHOS; do
    for r in $(seq "$REPS"); do
        echo ">> sequencial n=$n rep=$r"
        ./mc_sequencial "$n" | grep '^CSV,' | cut -d, -f2- >> "$SAIDA"
    done
    for p in $PROCS; do
        for r in $(seq "$REPS"); do
            echo ">> mpi p=$p n=$n rep=$r"
            mpirun -np "$p" ./mc_mpi "$n" | grep '^CSV,' | cut -d, -f2- >> "$SAIDA"
        done
    done
done
echo "Pronto: $SAIDA"
