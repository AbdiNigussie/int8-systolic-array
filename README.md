# When does a wider INT8 array pay off?

At four bytes per tick, two buffered 8 × 8 and 4 × 4 designs needed 2,688 and 2,496 ticks respectively for a 1 × 64 by 64 × 64 matrix-vector workload. At eight bytes per tick, 8 × 8 pulled ahead, 1,408 versus 1,680. On a 32 × 32 × 128 problem the larger array already wins at four bytes per tick. The crossover depends on the shape and buffering.

![Matrix-vector bandwidth sweep](results/bandwidth1.svg)
![Dense bandwidth sweep](results/bandwidth32.svg)

## What runs in hardware

```text
C++ tile sequencer and bandwidth limiter
    │  rows, columns, K                         32-byte input packets
    ↓                                                ↓
[command + clear] → [RTL controller] ← [one or two K=8 operand banks]
                         │                       │
                         └→ step + lane skew ←───┘
                                      ↓
                             signed D × D PEs
                                      ↓
                  output-stationary INT32 accumulators
                                      ↓
                             32-byte result stream → scalar checker
```

[systolic.sv](systolic.sv) is the supplied compute core. Each signed byte moves one neighbor per enabled tick. Each signed product extends to 32 bits and the running sum wraps modulo 2³². Synchronous clear wins even if advance is high. [stream.sv](stream.sv) implements tile control, buffering, skew, edge masking and drain. [stream_test.cpp](stream_test.cpp) chooses tiles, packs operands and schedules service. The rate limiter, external memory, commands across tiles and convolution lowering live outside the synthesizable design. This is a digital accelerator experiment separate from TriCIM.

## Reproduce

Use Python 3.10 or newer with assertions enabled. Run `python3 tools/audit.py` to check the saved evidence using the standard library. To rebuild in a clean temporary directory, start at this repository's root on Linux or WSL with Git, GNU Make and g++. Ubuntu 24.04 with Python 3.12 and the pinned packages was used for the reference runs.

```sh
python3 -m venv .venv
. .venv/bin/activate
python3 -m pip install -r requirements.txt
export VERILATOR=$(command -v verilator-cli)
export YOSYS=$(command -v yowasp-yosys)
make reproduce
```

Use `make regression` for the shorter suite. `make full` rebuilds results in this checkout. Individual commands are listed below.

```sh
make test stream
make synth controller_synth
python3 feeder.py
```

The original simulation is [archived](archive/local-baseline). [sim.cpp](sim.cpp) retains 300 baseline stress matrices per size with seeds 2027 and 123. The original extreme shapes depend on D. The measured ideal sweep now resets seed 2028 before generating its payloads for matched sizes. Signed extrema, pauses, simultaneous clear and advance, zero padding and a deliberate wrap (262,145 copies of −128 × −128 give 2³² + 16,384) are checked against a 64-bit scalar sum truncated to 32 bits. The [4 × 4](results/test4.txt) and [8 × 8](results/test8.txt) logs separate the wrap case.

Each streaming configuration also runs 70 tests, including identity, zeros, extrema, random input gaps, compute pauses and held result beats. The four runs replay the same matrix sequence, with separate timing RNGs. Inactive payload is poisoned to catch masking errors. Every real and padded result is checked. Input digests must match across all 16 configurations per shape. [feeder.py](feeder.py) independently checks all 128 measured cycle rows. The [buffer waveform](results/buffers.vcd) uses D=4, two banks, 3 × 4 × 17 and 8 B/tick. Trace occupancy, advancing, in_ready, in_valid, out_valid and out_last.

## Cycle derivation

In the ideal C++ feeder, A[i,p] enters row i at p+i and B[p,j] enters column j at p+j. They meet at p+i+j. In a 2 × 2 tile with K=3, element (1,1) receives its final pair at tick 4. Five advance ticks plus one clear give six clocks. A tile with r rows and c columns takes K+r+c−1 ticks including clear. Padded control replaces r,c with D. [Ideal 4](results/sweep4.csv) and [ideal 8](results/sweep8.csv) include 7 × 9 × 8, which trims from 90 to 81 and 46 to 37 ticks respectively. On 32 × 32 × 128, padding and trimming tie at 8,640 and 2,288.

**Streaming contract.** One accepted command clears the array in one tick. Supply positive dimensions with 1 ≤ r,c ≤ D, 1 ≤ K ≤ 65,535. Commands are accepted again after the final result packet. Each eight-step chunk is packed in increasing p, first D bytes of A then D bytes of B per step, lane zero in the least significant byte. Each packet has 32 bytes. Boundary lanes and unused final K steps occupy physical bytes, but only real steps advance. The controller masks inactive lanes to zero. Each bank holds 16D bytes. Two banks cost 128 bytes for D=4 or 256 bytes for D=8. The active tile drains all D² words in row-major order, including zero padding, eight results per beat. No inter-tile prefetch is assumed.

Empty banks wait. A fill waits for valid and ready. Full banks are consumed in order. A compute pause freezes PE data and skew position, while the other bank remains free to fill. Input starvation freezes computation once no bank is ready. Drain holds data through backpressure. Each chunk computes k' + r + c − 2 ticks, retaining all accumulators between chunks. Trailing zero injection lets operands finish crossing the active region. A single clear starts the next tile.

At budget B, the host grants one packet after every 32/B eligible service ticks. Results and inputs use this same budget in disjoint phases. At a tile boundary begin with empty buffers. For chunk i, let F be its fill completion, E its computation end, b the bank count and negative indices zero.

```text
F[i] = max(F[i−1], E[i−b]) + 16D/B
E[i] = max(E[i−1], F[i]) + k' + r + c − 2
tile ticks = 1 + E[last] + 4D²/B
```

The [bandwidth table](results/bandwidth.csv) separates wait (initial plus later), compute K steps, skew ticks, clear and drain. Those five quantities sum to cycles. Overlap counts input service concurrent with compute, already included in compute. Useful utilization is MNK / (D² × elapsed cycles). The ideal column excludes chunk boundaries and transfer time. A controlled bank comparison uses the same chunking, payloads, byte budget and output drain.

## Observations and limits

All four variants routed in Vivado 2024.1. At the 10 ns test target, internal setup slack ranged from −1.295 ns to −1.974 ns. The 8 × 8 two-bank version used 9,363 LUTs, including 1,024 for memory, and 3,045 flip-flops. Its critical path runs from the phase register through operand selection to an accumulator. The following cycle counts therefore support a comparison at equal assumed clocks only.

| 32 × 32 × 128 | Budget | Single bank | Two banks | Two-bank utilization |
|---|---:|---:|---:|---:|
| 4 × 4 | 4 B/tick | 31,808 | 18,368 | 44.60% |
| 8 × 8 | 4 B/tick | 14,864 | 9,584 | 21.37% |
| 4 × 4 | 32 B/tick | 16,576 | 14,656 | 55.90% |
| 8 × 8 | 32 B/tick | 6,800 | 5,840 | 35.07% |

At 4 B/tick on this dense shape, 8 × 8 still waits 2,400 ticks after initial fills. At 8 B/tick those refill waits disappear. The steady boundary demand is 2D bytes per advance, but skew gives extra time to prefetch. At K=8 there is no next chunk to overlap. A 2 × 2 × 3 job at 4 B/tick takes 38 versus 102 ticks on 4 × 4 and 8 × 8 for either bank count. Extra padding and drain explain why the wider design can lose.

The three convolution-derived shapes use M = output height × output width for batch one, N = output channels, K = filter height × filter width × input channels. Examples are 7 × 7 outputs, 16 filters of 3 × 3 × 8, giving (49,16,72), 4 × 4 outputs with 32 pointwise filters of depth 16 giving (16,32,16), and 3 × 3 outputs with eight 3 × 3 × 3 filters giving (9,8,27). Synthetic lowered matrices exclude im2col, spatial reuse, quantization and traffic outside these streams.

Yosys operator reports after process conversion and optimization count 16 or 64 multiply operations. [Controller examples](results/controller8-2.json) include the feeder. Generic operators and [Vivado routed resources](FPGA.md) have different meanings. Cycle ratios assume equal frequency. No board, power, energy or inference-accuracy measurement was performed.

## Provenance

This standalone snapshot imports the [AI-generated baseline](archive/handoff), [baseline rerun](archive/local-baseline) and subsequent AI-assisted implementation, tests and measurements from the private architecture portfolio at `8d3357b63f31`. The import preserves the recorded results. Its commit represents packaging, with no individual authorship claim. Run `make -C archive/handoff test` in a copy to exercise the original drivers.
