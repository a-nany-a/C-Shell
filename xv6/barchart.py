import pandas as pd
import matplotlib.pyplot as plt

data = pd.DataFrame({
    "Scheduler": ["FIFO", "RR", "MLFQ"],
    "Turnaround": [FIFO_TAT, RR_TAT, MLFQ_TAT],
    "Waiting": [FIFO_WAIT, RR_WAIT, MLFQ_WAIT],
    "Response": [FIFO_RESPONSE, RR_RESPONSE, MLFQ_RESPONSE],
})

data.plot(
    x="Scheduler",
    y=["Turnaround", "Waiting", "Response"],
    kind="bar"
)

plt.ylabel("Average time (ticks)")
plt.title("Scheduler Performance Comparison")
plt.tight_layout()
plt.savefig("scheduler_comparison.png", dpi=300)
plt.show()