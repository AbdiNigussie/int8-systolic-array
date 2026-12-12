VERILATOR ?= verilator
YOSYS ?= yosys
.PHONY: test synth clean
test: build4/Vsystolic build8/Vsystolic
	@mkdir -p results
	@set -e; for n in 4 8; do ./build$$n/Vsystolic >results/sweep$$n.csv 2>results/test$$n.txt || { cat results/test$$n.txt; exit 1; }; cat results/test$$n.txt; done
	python3 analyze.py
build%/Vsystolic: systolic.sv sim.cpp
	$(VERILATOR) --cc --exe --build -j 3 -Wall -GD=$* -CFLAGS "-DARRAY_DIM=$*" --top-module systolic --Mdir build$* systolic.sv sim.cpp
synth:
	@mkdir -p results
	@set -e; for n in 4 8; do $(YOSYS) -q -p "read_verilog -sv systolic.sv; chparam -set D $$n systolic; hierarchy -top systolic; proc; opt; check -assert; tee -o results/operators$$n.json stat -json"; done
clean:
	rm -rf build4 build8
