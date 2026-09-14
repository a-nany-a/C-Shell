import csv
import sys

if len(sys.argv) != 3:
    print("usage: python3 extract_mlfq.py RAW_FILE OUTPUT_CSV")
    sys.exit(1)

raw_file = sys.argv[1]
out_file = sys.argv[2]
rows = []

with open(raw_file, "r", encoding="utf-8") as f:
    for line in f:
        parts = line.split()
        if len(parts) == 4 and parts[0] == "MLFQ":
            try:
                tick = int(parts[1])
                pid = int(parts[2])
                queue = int(parts[3])
            except ValueError:
                continue
            rows.append((pid, tick, queue))

rows.sort(key=lambda row: (row[1], row[0]))

with open(out_file, "w", newline="", encoding="utf-8") as f:
    writer = csv.writer(f)
    writer.writerow(["pid", "tick", "queue"])
    writer.writerows(rows)

print(f"wrote {len(rows)} MLFQ trace rows to {out_file}")
