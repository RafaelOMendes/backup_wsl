#include "mpi.h"
#include <stdio.h>
 
int main(int argc, char *argv[])
{
    MPI_Init(&argc, &argv);

    int total_processos;
    MPI_Comm_size(MPI_COMM_WORLD, &total_processos);

    printf("A quantidade total de nós no cluster é: %d\n", total_processos);

    int id_processo;
    MPI_Comm_rank(MPI_COMM_WORLD, &id_processo);

    printf("Olá sou um worker %d!\n", id_processo);

    if (id_processo == 0) {
      int valor_numerico = 15;
      MPI_Send(&valor_numerico, 1, MPI_INT, 1, 5, MPI_COMM_WORLD);
    } else {
      int valor_recebido;
      MPI_Status status;
      MPI_Recv(&valor_recebido, 1, MPI_INT, 0, 5, MPI_COMM_WORLD, &status);
      printf("O valor recebido foi %d\n", valor_recebido);
    }

    MPI_Finalize();
    return 0;
}