# Dehradun Emergency Relief Control

Native Win32 C17 prototype for rapid center lookup, stock sorting, directory search, and operational readiness summaries across Dehradun and nearby towns.

## Build in VS Code with GCC/MinGW

```bash
gcc -std=c17 -O2 -Wall -Wextra main.c -o relief.exe -mwindows -luser32 -lgdi32
```

Run `relief.exe` from the project directory. The seed CSVs are human-readable and the generator creates synthetic expansion files with an explicit `Record_Type` column so generated scenarios are not confused with verified field records.

## Generate expanded datasets

```bash
python generate_datasets.py --rows 1200
```

This writes three expanded CSVs: relief centers, road segments, and rainfall/flood-risk records. The checked-in seed files contain the Dehradun-area operational starter catalog and a compact road/risk history for testing the application.

## Data note

The seed catalog is structured for application testing and dispatch workflow design. Before production deployment, confirm every facility name, coordinate, capacity, stock value, road condition, and phone number with the relevant district administration and emergency services. The generator is a scenario-data tool, not a source of factual facility verification.
