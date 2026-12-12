# 03 · Signed INT8 output-stationary array

**Question.** How much time does a systolic array waste draining inactive rows and columns at the edge of a matrix?

Each processing element holds a signed 32-bit running sum. A signed byte moves right and a signed weight moves down on each enabled edge. Their signed 16-bit product is sign-extended before accumulation. All sums and pipeline registers freeze during a stall. Synchronous clear takes priority. The C++ controller schedules tiles, applies the input skew and observes the result bus in parallel.

## Derive the timing

For C = A[M,K] × B[K,N], inject A[i,p] into row i at tick p+i. Inject B[p,j] into column j at tick p+j. Both operands reach element (i,j) at tick p+i+j. The last product in an r × c active tile arrives at zero-based tick K−1+r−1+c−1. Including tick zero and one clear edge gives **K + r + c − 1 cycles** per tile.

The padded controller waits for a full D × D square even on edges. The trimmed controller substitutes actual r and c. For R = ceil(M/D) and Ctiles = ceil(N/D), total trimmed cycles are R × Ctiles × (K−1) + M × Ctiles + N × R. Useful utilization is MNK divided by D² times total cycles. Every sweep includes clear and excludes random stalls.

## Measured RTL cycles

| M, N, K | Array | Padded | Trimmed | Trimmed utilization |
| --- | --- | ---: | ---: | ---: |
| 7, 9, 8 | 4 × 4 | 90 | 81 | 38.89% |
| 7, 9, 8 | 8 × 8 | 46 | 37 | 21.28% |
| 32, 32, 128 | 4 × 4 | 8,640 | 8,640 | 94.81% |
| 32, 32, 128 | 8 × 8 | 2,288 | 2,288 | 89.51% |

For 7 × 9 outputs on the 8 × 8 array, the two tiles are 7 × 8 and 7 × 1. The trimmed controller waits 22 + 15 = 37 cycles. A full-size drain takes 23 + 23 = 46 cycles. The 8 × 8 design finishes faster in cycles even though its processing elements spend a smaller fraction doing useful work. The divisible example is a control where trimming should have no effect.

## Reproduce and inspect

```sh
make test
make synth
```

The regression runs 300 signed matrix products per size including extrema, partial tiles, randomized stalls and long reductions. The scalar oracle accumulates in 64 bits and checks the low 32 bits of the result and zero padding. The two sizes use the same initial seeds. Their extreme cases depend on D. Each comparison of padded versus trimmed cycles uses the same input matrices. See [4 × 4 results](results/sweep4.csv), [8 × 8 results](results/sweep8.csv), and the `test*.txt` logs. `analyze.py` checks all 32 sweep rows against the equations. Yosys reports 16 and 64 multiply operators respectively after optimization.

This is the compute core. There is no RTL memory controller, DMA, SRAM capacity model, quantization pipeline or FPGA board integration. External bandwidth, output readout, timing closure, energy and accuracy are unmeasured. A credible research extension would add a finite-bandwidth feeder and sweep the point where 8 × 8 loses its cycle advantage. Compare both array sizes under the same byte budget and report stall cycles separately.
