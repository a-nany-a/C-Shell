import pandas as pd
import matplotlib.pyplot as plt

INPUT = "mlfq_trace.csv"
OUTPUT = "mlfq_timeline.png"
USERNAME = "ananyabelakoppa"

data = pd.read_csv(INPUT)

if data.empty:
    raise SystemExit("mlfq_trace.csv contains no MLFQ trace rows")

plt.figure(figsize=(10, 6))

# Kernel ticks begin at boot.  The workload's first trace entry is the
# scheduler-test origin used for the x-axis, while boost markers are computed
# from the original global tick values below.
start_tick = int(data["tick"].min())
data["elapsed_tick"] = data["tick"] - start_tick

for pid, group in data.groupby("pid"):
    # A demotion and its enqueue can happen in one tick.  Preserve the final
    # state for each tick, then draw the state as a timeline instead of a
    # cloud of unrelated points.
    group = group.sort_values("tick").groupby("tick", as_index=False).tail(1)
    line, = plt.step(group["elapsed_tick"], group["queue"], where="post",
                     linewidth=1.3, label=f"PID {pid}")
    plt.scatter(group["elapsed_tick"], group["queue"], s=14, zorder=3,
                color=line.get_color())

# Mark every global 48-tick priority boost.
first_tick = int(data["tick"].min())
last_tick = int(data["tick"].max())
first_boost = ((first_tick + 47) // 48) * 48

for boost_tick in range(first_boost, last_tick + 1, 48):
    plt.axvline(boost_tick - start_tick, linestyle="--", alpha=0.25)

plt.xlabel("Time elapsed (ticks)")
plt.ylabel("Queue ID")
plt.yticks([0, 1, 2, 3])
plt.ylim(-0.25, 3.25)
plt.title("MLFQ Queue Timeline (dashed lines: 48-tick priority boosts)")
plt.legend()

plt.text(
    0.5,
    0.02,
    USERNAME,
    transform=plt.gcf().transFigure,
    ha="center",
    alpha=0.5,
)

plt.tight_layout(rect=(0, 0.04, 1, 1))
plt.savefig(OUTPUT, dpi=300)
print(f"saved {OUTPUT}")
plt.show()
