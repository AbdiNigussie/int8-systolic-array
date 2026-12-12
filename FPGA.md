# Routed FPGA experiments

## What the clock means

The upstream MotorControl-SoC project selects **xc7z010iclg225-1L**. This experiment used the same part with Vivado 2024.1 build 5076996. The processor project supplied no usable board timing contract for these interfaces. The **10.000 ns** test clock is an experimental choice. Every variant has a single clock and the same target.

```tcl
create_clock -name core -period 10.0 [get_ports clk]
```

[Implementation script](tools/implement.tcl) runs out-of-context synthesis with rebuilt hierarchy, optimization, placement, routing, utilization, timing and route-status reports. Worst setup and hold are taken from internal register-to-register paths. Positive slack means the reported check passed. Negative setup slack means that path misses the target, even if the routing itself completed.

Out-of-context ports have no package pins, input delays or output delays. Vivado warns that external connections lack partition pin locations. Port timing and any combinational path through the enclosing interconnect are **unmeasured**. The route counts cover the routable internal nets. No bitstream, board run, external clock characterization, power result or ARM timing result is included.

Vivado also warns that HD.CLK_SRC is unset. There is no enclosing clock-buffer location in this experiment, so clock insertion delay and skew estimates are incomplete. Even a positive margin of a few hundredths of a nanosecond is insufficient to assert system timing closure.

## Routed results

All four completed builds routed every routable net with zero reported routing errors. Each reported zero block RAM tiles and zero DSPs. Each variant missed the setup target at 10 ns. All reported hold slacks are positive. These values are conditional on the clock and interface assumptions above.

| Design | Placement | Setup ns | Hold ns | LUT | FF | LUT memory | Routed nets |
|---|---|---:|---:|---:|---:|---:|---:|
| 4 × 4, one bank | Default | −1.295 | +0.165 | 2,429 | 1,270 | 0 | 3,012 |
| 4 × 4, two banks | Default | −1.484 | +0.100 | 2,933 | 777 | 512 | 3,684 |
| 8 × 8, one bank | Default | −1.748 | +0.174 | 8,251 | 4,043 | 0 | 10,444 |
| 8 × 8, two banks | Default | −1.974 | +0.071 | 9,363 | 3,045 | 1,024 | 12,006 |

## Reproduce

Run from the repository root in an environment with Vivado on PATH, or set VIVADO to the full launcher path. Use one flow at a time. The output directory is ignored because full Vivado logs contain local paths and implementation metadata.

```sh
python3 tools/vivado.py stream
# After the same runs, collect the local reports again without invoking Vivado
python3 tools/vivado.py --collect
```

`make fpga` runs the full comparison. The collector checks completion, top, parameters, part, period, utilization, routed net counts, error count and both slack values before exporting compact results. Use a fresh checkout to compare another part with the PART override. Keep the matching local reports for collection. For each design the ignored build directory contains .xdc, .log, .time.rpt, .util.rpt, .route.rpt and .csv files. The tool used its installed Tcl store when the local store was unwritable.

## INT8 array

[Controller results](results/vivado.csv) use the default placement and routing for all variants. Parameter is the square dimension D. Banks selects one or two eight-step buffers. The top includes the command interface, input banks, skew control, PE grid, accumulation and output stream. The simulated memory-service budget and tile scheduler stay outside.

LUT memory is a subset of total LUTs. The one-bank and two-bank representations can infer different storage primitives, so a larger logical capacity need not use more flip-flops. A zero DSP count is compatible with a functioning multiplier when the tool maps operations to logic. The simulated byte budgets do not establish these rates on a board.

For the 4 × 4 controller, adding the second bank changes flip-flop usage from 1,270 to 777 while 512 LUTs become memory. The single-bank worst path starts at bit 12 of the remaining K count and ends at accumulator bit 29. In the double-buffered version the bank select instead feeds the longest accumulator path. Registering the operand selection is a candidate experiment, with extra latency and corresponding valid tracking to be checked.
