import csv
import statistics
import matplotlib.pyplot as plt

HYB = "Hybrid(OpenMP + MPI)"

with open("raw_timings.csv") as f:
    rows = list(csv.DictReader(f))

def get_median(version, procs, threads, dataset, column):
    vals = []
    for r in rows:
        if (r["version"] == version and
            int(r["procs"]) == procs and
            int(r["threads"]) == threads and
            r["dataset"] == dataset):
            vals.append(float(r[column]))
    return statistics.median(vals)

def get_best(version, dataset):
    seen = set()
    for r in rows:
        if r["version"] == version and r["dataset"] == dataset:
            seen.add((int(r["procs"]), int(r["threads"])))

    best_analysis = None
    best_read = None
    best_label = ""
    for p, t in seen:
        a = get_median(version, p, t, dataset, "analysis_time")
        rd = get_median(version, p, t, dataset, "read_time")
        if best_analysis is None or a < best_analysis:
            best_analysis = a
            best_read = rd
            best_label = f"{p}x{t}" if version == HYB else f"{p*t}"
    return best_analysis, best_read, best_label

p_list = [1, 2, 4, 8]
hybrid_combos = [(1, 4), (2, 2), (4, 1)]

# Sequential baseline on large dataset
seq_large = get_median("Sequential", 1, 1, "large", "analysis_time")

# Calculate speedup and efficiency on large dataset
omp_speedup = [seq_large / get_median("OpenMP", 1, p, "large", "analysis_time") for p in p_list]
mpi_speedup = [seq_large / get_median("MPI", p, 1, "large", "analysis_time") for p in p_list]
hyb_speedup = [seq_large / get_median(HYB, p, t, "large", "analysis_time") for p, t in hybrid_combos]

omp_eff = [(s / p) * 100 for s, p in zip(omp_speedup, p_list)]
mpi_eff = [(s / p) * 100 for s, p in zip(mpi_speedup, p_list)]
hyb_eff = [(s / (p * t)) * 100 for s, (p, t) in zip(hyb_speedup, hybrid_combos)]

# --- Graph 1: Speedup vs p ---
plt.figure(figsize=(7, 5))
plt.plot(p_list, p_list, "--", color="black", label="Ideal (S = p)")
plt.plot(p_list, omp_speedup, marker="o", label="OpenMP")
plt.plot(p_list, mpi_speedup, marker="s", label="MPI")

for i, (p, t) in enumerate(hybrid_combos):
    x_pos = (p * t) - 0.4 + i * 0.4
    plt.scatter(x_pos, hyb_speedup[i], color="red", marker="^")
    plt.text(x_pos, hyb_speedup[i] + 0.12, f"{p}x{t}", fontsize=8, ha="center")
plt.scatter([], [], color="red", marker="^", label="Hybrid")

plt.title("Speedup vs Workers (Large Dataset)")
plt.xlabel("Workers (p)")
plt.ylabel("Speedup (T1 / Tp)")
plt.xticks(p_list)
plt.grid(True)
plt.legend()
plt.tight_layout()
plt.savefig("graph1_speedup.png")
plt.close()

# --- Graph 2: Efficiency vs p ---
plt.figure(figsize=(7, 5))
plt.plot(p_list, omp_eff, marker="o", label="OpenMP")
plt.plot(p_list, mpi_eff, marker="s", label="MPI")

for i, (p, t) in enumerate(hybrid_combos):
    x_pos = (p * t) - 0.4 + i * 0.4
    plt.scatter(x_pos, hyb_eff[i], color="red", marker="^")
    plt.text(x_pos, hyb_eff[i] + 2, f"{p}x{t}", fontsize=8, ha="center")
plt.scatter([], [], color="red", marker="^", label="Hybrid")

plt.title("Efficiency vs Workers (Large Dataset)")
plt.xlabel("Workers (p)")
plt.ylabel("Efficiency (%)")
plt.xticks(p_list)
plt.grid(True)
plt.legend()
plt.tight_layout()
plt.savefig("graph2_efficiency.png")
plt.close()

# --- Graph 3: Analysis Time vs Dataset Size (best config per version) ---
datasets = ["small", "medium", "large"]
versions = ["Sequential", "OpenMP", "MPI", HYB]
x = [0, 1, 2]
w = 0.2

plt.figure(figsize=(7, 5))
for idx, ver in enumerate(versions):
    times = [get_best(ver, ds)[0] for ds in datasets]
    pos = [i + (idx - 1.5) * w for i in x]
    label_name = "Hybrid" if ver == HYB else ver
    plt.bar(pos, times, width=w, label=f"{label_name} (best)")

plt.title("Analysis Time vs Dataset Size")
plt.xlabel("Dataset")
plt.ylabel("Median Analysis Time (s)")
plt.xticks(x, ["small.csv", "medium.csv", "large.csv"])
plt.yscale("log")
plt.grid(True, axis="y")
plt.legend()
plt.tight_layout()
plt.savefig("graph3_time_vs_size.png")
plt.close()

# --- Graph 4: Read Time vs Analysis Time (stacked bar, large dataset) ---
labels = []
read_vals = []
analysis_vals = []

for ver in versions:
    a, r, cfg = get_best(ver, "large")
    short_name = "Hybrid" if ver == HYB else ver
    labels.append(f"{short_name}\n({cfg})")
    read_vals.append(r)
    analysis_vals.append(a)

plt.figure(figsize=(7, 5))
plt.bar(labels, read_vals, width=0.5, label="Read time")
plt.bar(labels, analysis_vals, width=0.5, bottom=read_vals, label="Analysis time")

for i in range(len(labels)):
    total = read_vals[i] + analysis_vals[i]
    plt.text(i, total + 0.02, f"{total:.3f}s", ha="center", fontsize=9)

plt.title("Read Time vs Analysis Time (Large Dataset)")
plt.ylabel("Time (s)")
plt.grid(True, axis="y")
plt.legend()
plt.tight_layout()
plt.savefig("graph4_stacked.png")
plt.close()

print("Saved all 4 PNG graphs!")