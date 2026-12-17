import subprocess
import csv
import os

RUNS = 5

# (version, processes, threads, working_dir, command)
configs = [
    ("Sequential", 1, 1, "../Sequential", ["./seq"]),
    ("OpenMP", 1, 1, "../OpenMP", ["./open"]),
    ("OpenMP", 1, 2, "../OpenMP", ["./open"]),
    ("OpenMP", 1, 4, "../OpenMP", ["./open"]),
    ("OpenMP", 1, 8, "../OpenMP", ["./open"]),
    ("MPI", 1, 1, "../MPI", ["mpirun", "-np", "1", "./main"]),
    ("MPI", 2, 1, "../MPI", ["mpirun", "-np", "2", "./main"]),
    ("MPI", 4, 1, "../MPI", ["mpirun", "--oversubscribe", "-np", "4", "./main"]),
    ("MPI", 8, 1, "../MPI", ["mpirun", "--oversubscribe", "-np", "8", "./main"]),
    ("Hybrid(OpenMP + MPI)", 1, 4, "../Hybrid(OpenMP + MPI)", ["mpirun", "-np", "1", "./hybrid"]),
    ("Hybrid(OpenMP + MPI)", 2, 2, "../Hybrid(OpenMP + MPI)", ["mpirun", "-np", "2", "./hybrid"]),
    ("Hybrid(OpenMP + MPI)", 4, 1, "../Hybrid(OpenMP + MPI)", ["mpirun", "--oversubscribe", "-np", "4", "./hybrid"]),
]

def get_times(output):
    data = {}
    dataset = ""
    for line in output.splitlines():
        if "Small CSV" in line:
            dataset = "small"
        elif "Medium CSV" in line:
            dataset = "medium"
        elif "Large CSV" in line:
            dataset = "large"
        elif "Statistical Analysis" in line:
            if dataset not in data:
                data[dataset] = {}
            data[dataset]["analysis"] = float(line.split()[-1])
        elif "File Analysis:" in line:
            if dataset not in data:
                data[dataset] = {}
            data[dataset]["read"] = float(line.split()[-1])
    return data

with open("raw_timings.csv", "w", newline="") as f:
    writer = csv.writer(f)
    writer.writerow(["version", "procs", "threads", "dataset", "run", "read_time", "analysis_time"])
    
    for version, procs, threads, work_dir, cmd in configs:
        env = os.environ.copy()
        env["OMP_NUM_THREADS"] = str(threads)
        print(f"Running {version} (P={procs}, T={threads})...")
        
        for r in range(1, RUNS + 1):
            result = subprocess.run(cmd, capture_output=True, text=True, env=env, cwd=work_dir)
            if result.returncode != 0:
                print(f"  Error on run {r}: {result.stderr.strip()}")
                continue
            
            times = get_times(result.stdout)
            for ds in ["small", "medium", "large"]:
                if ds in times:
                    read_t = times[ds]["read"]
                    analysis_t = times[ds]["analysis"]
                    writer.writerow([version, procs, threads, ds, r, read_t, analysis_t])
            f.flush()
            print(f"  run {r}/{RUNS} done")

print("Finished! Saved raw_timings.csv")
