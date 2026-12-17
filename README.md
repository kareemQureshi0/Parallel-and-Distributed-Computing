# CS-401 Semester Project: Parallel and Distributed Student Result Analysis System

**Course:** CS-363 Parallel and Distributed Computing  
**Instructor:** Dr. Tariq Sadad  
**Language:** C (C11), GCC, OpenMP, Open MPI  
**Group:** Group Member Names (`Abdul Kareem`, `Ahmed Bin Tariq`)

---

## Overview

This project implements a deterministic student result analysis pipeline in C across four execution paradigms:
1. **Sequential** (`Sequential/sequential.c`) — single-pass baseline.
2. **OpenMP** (`OpenMP/openmp.c`) — shared-memory multithreading using static scheduling, lock-free reductions, and 64-byte cache-line-aligned per-thread structs.
3. **MPI** (`MPI/mpi.c`) — distributed-memory message passing using `MPI_Bcast`, `MPI_Scatterv`, `MPI_Reduce` (`MPI_SUM`, `MPI_MINLOC`, `MPI_MAXLOC`), and `MPI_Gather`.
4. **Hybrid MPI+OpenMP** (`Hybrid(OpenMP + MPI)/hybrid.c`) — initialized with `MPI_THREAD_FUNNELED`, combining inter-process MPI distribution with intra-process OpenMP parallelism.

All four versions compute the exact same eight statistics across three generated CSV datasets (`small.csv`, `medium.csv`, `large.csv`).

---

## Folder Structure

```text
GroupNN_ResultAnalysis/
├── Sequential/
│   └── sequential.c
├── OpenMP/
│   └── openmp.c
├── MPI/
│   └── mpi.c
├── Hybrid(OpenMP + MPI)/
│   └── hybrid.c
├── Plotting/
│   ├── raw_timings.csv
│   ├── run_bench.py
│   ├── plots.py
│   ├── graph1_speedup.png
│   ├── graph2_efficiency.png
│   ├── graph3_time_vs_size.png
│   └── graph4_stacked.png
├── Makefile
├── check_correctness.sh
├── README.md
└── GroupNN_Report.pdf
```

*(Generated CSV datasets are excluded from this archive as required.)*

---

## Machine Specifications


| Specification | Details |
| :--- | :--- |
| **CPU Model** |  Intel Core i5-3rd Gen |
| **Physical Cores / Threads** |  2 cores / 4 threads |
| **RAM** | 8 GB ddr3 |
| **Operating System** | e.g., Ubuntu 24.04 LTS (Linux) |
| **GCC Version** | e.g., gcc (Ubuntu) 13.3.0 |
| **Open MPI Version** | e.g., Open MPI 4.1.6 |

---

## Build Instructions

All four executables are compiled with `-O2 -std=c11` using the included `Makefile`:

```bash
# Build all four versions
make

# Clean compiled binaries
make clean
```

---

## Dataset Generation

Generate the three datasets with seed `2026` using the provided `gen_students.c`:

```bash
gcc -O2 gen_students.c -o gen_students
./gen_students 100000 small.csv
./gen_students 1000000 medium.csv
./gen_students 10000000 large.csv
```

Place `small.csv`, `medium.csv`, and `large.csv` in each version's directory (or adjust paths as needed) before running.

---

## Run Commands

### 1. Sequential
```bash
cd Sequential
./seq
```

### 2. OpenMP
```bash
cd OpenMP
OMP_NUM_THREADS=1 ./open
OMP_NUM_THREADS=2 ./open
OMP_NUM_THREADS=4 ./open
OMP_NUM_THREADS=8 ./open
```

### 3. MPI
```bash
cd MPI
mpirun -np 1 ./main
mpirun -np 2 ./main
mpirun --oversubscribe -np 4 ./main
mpirun --oversubscribe -np 8 ./main
```

### 4. Hybrid (MPI + OpenMP)
```bash
cd "Hybrid(OpenMP + MPI)"
OMP_NUM_THREADS=4 mpirun -np 1 ./hybrid
OMP_NUM_THREADS=2 mpirun -np 2 ./hybrid
OMP_NUM_THREADS=1 mpirun --oversubscribe -np 4 ./hybrid
```

---

## Correctness Verification

Run the automated `diff` verification script (excludes timing lines):

```bash
bash check_correctness.sh
```

---

## Benchmarking and Plots

Run all configurations 5 times each and record results to `raw_timings.csv`:

```bash
cd Results
python3 run_bench.py
```

Generate the four required performance PNG graphs from `raw_timings.csv`:

```bash
cd Results
python3 plots.py
```