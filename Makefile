CC = gcc
MPICC = mpicc
CFLAGS = -O2 -std=c11

all: seq open main hybrid

seq: Sequential/sequential.c
	$(CC) $(CFLAGS) -fopenmp $< -o Sequential/seq

open: OpenMP/openmp.c
	$(CC) $(CFLAGS) -fopenmp $< -o OpenMP/open

main: MPI/mpi.c
	$(MPICC) $(CFLAGS) $< -o MPI/main

hybrid: Hybrid(OpenMP\ +\ MPI)/hybrid.c
	$(MPICC) $(CFLAGS) -fopenmp "$<" -o "Hybrid(OpenMP + MPI)/hybrid"

clean:
	rm -f Sequential/seq OpenMP/open MPI/main "Hybrid(OpenMP + MPI)/hybrid"
