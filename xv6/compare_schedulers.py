import sys
import pandas as pd
import matplotlib.pyplot as plt

if len(sys.argv) != 4:
    print("usage: python3 compare_schedulers.py FIFO.csv RR.csv MLFQ.csv")
    sys.exit(1)

files = {
    "FIFO": sys.argv[1],
    "RR": sys.argv[2],
    "MLFQ": sys.argv[3],
}

results = []

for scheduler, filename in files.items():
    data = pd.read_csv(filename)

    if data.empty:
        raise SystemExit(f"{filename} contains no process records")

    data["turnaround"] = data["completion"] - data["arrival"]
    data["response"] = data["first_run"] - data["arrival"]

    results.append({
        "Scheduler": scheduler,
        "Turnaround": data["turnaround"].mean(),
        "Waiting": data["waiting_ticks"].mean(),
        "Response": data["response"].mean(),
    })

result = pd.DataFrame(results)

print("\nAverage scheduler performance (ticks)\n")
print(result.to_string(index=False, float_format=lambda x: f"{x:.2f}"))

result.to_csv("scheduler_comparison.csv", index=False)

ax = result.plot(
    x="Scheduler",
    y=["Turnaround", "Waiting", "Response"],
    kind="bar",
    figsize=(9, 6),
)

ax.set_ylabel("Average time (ticks)")
ax.set_title("FIFO vs RR vs MLFQ")
plt.xticks(rotation=0)
plt.tight_layout()
plt.savefig("scheduler_comparison.png", dpi=300)
print("\nsaved scheduler_comparison.csv")
print("saved scheduler_comparison.png")
plt.show()
