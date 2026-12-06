# Serial Capture Inspector

Tell a quiet sensor apart from a noisy log parser. This offline C++ tool audits timestamped logs from serial bench tests and compares the observed cadence against a known-good capture.

## Build and run

Requires a C++17 compiler with integer `<charconv>` support. No external libraries or device access.

```sh
g++ -std=c++17 -O2 -Wall -Wextra inspector.cpp -o serial-capture-inspector
./serial-capture-inspector 100 10 examples/faulty.tsv examples/baseline.tsv
sh test.sh
```

Here each channel should emit every 100 ms, with an inclusive tolerance of 10 ms. The synthetic capture flags one malformed temperature reading, a 300 ms interval without a valid temperature sample, and a duplicate fan timestamp. The baseline is regular, and the temperature mean interval increases by 100 ms in the faulty run.

The baseline argument is optional. Use it to compare per-channel means and gap counts without requiring clocks to start at the same time. Channels present in only one capture and channels with too few readings to calculate intervals are reported rather than inferred.

## Input contract

Supply a UTF-8 TSV file with three fields per data line: **nonnegative integer milliseconds**, **channel ID**, and **finite numeric reading**. Channel IDs use ASCII letters, digits, underscores, dashes, and periods. Empty lines and lines beginning with `#` are ignored; use a comment for a header. Use one expected period for the selected channels; separate logs first if channels run at different rates.

- The clock must strictly increase within each channel. Interleaved channels are allowed.
- Malformed rows and duplicate or backward timestamps never replace the last usable timestamp.
- A gap means a longer-than-expected interval between **valid** readings. The auditor cannot tell whether the device emitted nothing or invalid bytes were logged, and it cannot infer silence before the first reading or after the last.
- Means summarize accepted intervals (including long gaps). Compare captures of similar duration before treating raw gap-count differences as regressions.

Exit **0** for no findings, **1** for identified issues, and **2** for invalid arguments, unreadable input, or no usable readings. Baseline findings affect the exit code too.

MIT licensed. The example captures are synthetic.
