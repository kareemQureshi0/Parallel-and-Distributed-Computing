#!/bin/bash

# Run each version inside its own directory so it finds the CSV files,
# and write output back to Implementation/
(cd "Sequential" && ./seq) | grep -vE "Statistical Analysis|File Analysis" > out_seq.txt
(cd "OpenMP" && OMP_NUM_THREADS=4 ./open) | grep -vE "Statistical Analysis|File Analysis" > out_omp.txt
(cd "MPI" && mpirun -np 4 --oversubscribe ./main) | grep -vE "Statistical Analysis|File Analysis" > out_mpi.txt
(cd "Hybrid(OpenMP + MPI)" && OMP_NUM_THREADS=2 mpirun -np 2 --oversubscribe ./hybrid) | grep -vE "Statistical Analysis|File Analysis" > out_hyb.txt

echo "--- Checking OpenMP vs Sequential ---"
diff -u out_seq.txt out_omp.txt && echo "MATCH!"

echo "--- Checking MPI vs Sequential ---"
diff -u out_seq.txt out_mpi.txt && echo "MATCH!"

echo "--- Checking Hybrid vs Sequential ---"
diff -u out_seq.txt out_hyb.txt && echo "MATCH!"
