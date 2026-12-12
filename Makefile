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
	rm -rf build4 build8 build4_1 build4_2 build8_1 build8_2

.PHONY: stream controller_synth
stream: build4_1/Vstream build4_2/Vstream build8_1/Vstream build8_2/Vstream
	@mkdir -p results
	@set -e; for c in 4_1 4_2 8_1 8_2; do ./build$$c/Vstream >results/stream$$c.csv 2>results/stream$$c.txt || { cat results/stream$$c.txt; exit 1; }; done
	python3 feeder.py
build%/Vstream: stream.sv systolic.sv stream_test.cpp
	$(VERILATOR) --cc --exe --build -j 3 --trace --top-module stream -GD=$(firstword $(subst _, ,$*)) -GBANKS=$(lastword $(subst _, ,$*)) -CFLAGS "-DARRAY_DIM=$(firstword $(subst _, ,$*)) -DBUFFERS=$(lastword $(subst _, ,$*))" --Mdir build$* stream.sv systolic.sv stream_test.cpp
controller_synth:
	@mkdir -p results
	@set -e; for n in 4 8; do for b in 1 2; do $(YOSYS) -q -p "read_verilog -sv systolic.sv stream.sv; chparam -set D $$n -set BANKS $$b stream; hierarchy -top stream; proc; flatten; opt; check -assert; tee -o results/controller$$n-$$b.json stat -json"; done; done

.PHONY: regression full evidence plots reproduce
regression: test stream
full: regression synth controller_synth
	$(MAKE) plots evidence
evidence:
	python3 tools/audit.py
plots:
	python3 tools/plot.py
.PHONY: fpga
fpga:
	python3 tools/vivado.py
reproduce:
	python3 tools/reproduce.py
