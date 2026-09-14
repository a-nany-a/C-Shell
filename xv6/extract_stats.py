import csv
import sys

if len(sys.argv) != 3:
    print("usage: python3 extract_stats.py RAW_FILE OUTPUT_CSV")
    sys.exit(1)

raw_file = sys.argv[1]
out_file = sys.argv[2]
rows = []

with open(raw_file, "r", encoding="utf-8") as f:
    for line in f:
        parts = line.split()
        # A STAT record is its tag plus six numeric fields.
        if len(parts) == 7 and parts[0] == "STAT":
            try:
                pid, arrival, first, completion, cpu, waiting = map(int, parts[1:])
            except ValueError:
                continue
            rows.append((pid, arrival, first, completion, cpu, waiting))

rows.sort(key=lambda row: row[0])

with open(out_file, "w", newline="", encoding="utf-8") as f:
    writer = csv.writer(f)
    writer.writerow(["pid", "arrival", "first_run", "completion", "cpu_ticks", "waiting_ticks"])
    writer.writerows(rows)

print(f"wrote {len(rows)} process records to {out_file}")
