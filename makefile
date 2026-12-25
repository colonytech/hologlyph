LEAN_BIN       ?= $(shell command -v lean 2>/dev/null || echo $(HOME)/.elan/bin/lean)
PULSAR_DIR     ?= $(abspath ../pulsar)
PULSAR_LEAN_DIR ?= $(PULSAR_DIR)/proofs/lean
NVCC_HOST_CC   ?= clang-14

.PHONY: all lean swarmchamber verify-v030 verify-v040 verify-v050 verify-v060 atlas visualizers clean

all: lean swarmchamber verify-v060

lean:
	@cd proofs/lean && \
	LEAN_PATH=$(PULSAR_LEAN_DIR):. $(LEAN_BIN) -R . -DwarningAsError=true -o hologlyph_code.olean hologlyph_code.lean && \
	LEAN_PATH=$(PULSAR_LEAN_DIR):. $(LEAN_BIN) -R . -DwarningAsError=true -o hologlyph_optimality.olean hologlyph_optimality.lean && \
	LEAN_PATH=$(PULSAR_LEAN_DIR):. $(LEAN_BIN) -R . -DwarningAsError=true -o hyperglyph_4d.olean hyperglyph_4d.lean && \
	LEAN_PATH=$(PULSAR_LEAN_DIR):. $(LEAN_BIN) -R . -DwarningAsError=true -o omniglyph_nd.olean omniglyph_nd.lean

swarmchamber:
	@mkdir -p wasm && cd swarmchamber && \
	gcc   -O0 -std=c11 -Wall -Wextra -Werror -ffp-contract=off -frounding-math hologlyph_cpu.c -lm -o hologlyph_cpu_gcc_o0 && \
	gcc   -O3 -std=c11 -Wall -Wextra -Werror -ffp-contract=off -frounding-math hologlyph_cpu.c -lm -o hologlyph_cpu_gcc && \
	clang -O3 -std=c11 -Wall -Wextra -Werror -ffp-contract=off -frounding-math hologlyph_cpu.c -lm -o hologlyph_cpu_clang && \
	clang -O1 -g -fsanitize=address,undefined -std=c11 -Wall -Wextra -Werror -ffp-contract=off -frounding-math hologlyph_cpu.c -lm -o hologlyph_cpu_asan && \
	gcc   -O0 -std=c11 -Wall -Wextra -Werror -ffp-contract=off -fopenmp hologlyph_opt_cpu.c -o hologlyph_opt_cpu_gcc_o0 && \
	gcc   -O3 -march=native -std=c11 -Wall -Wextra -Werror -ffp-contract=off -fopenmp hologlyph_opt_cpu.c -o hologlyph_opt_cpu_gcc_o3 && \
	clang -O3 -march=native -std=c11 -Wall -Wextra -Werror -ffp-contract=off hologlyph_opt_cpu.c -o hologlyph_opt_cpu_clang_o3 && \
	clang -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -std=c11 -Wall -Wextra -Werror -ffp-contract=off hologlyph_opt_cpu.c -o hologlyph_opt_cpu_asan && \
	gcc   -O0 -std=c11 -Wall -Wextra -Werror -ffp-contract=off -I$(PULSAR_DIR)/include hologlyph_grp1_core.c $(PULSAR_DIR)/src/highwayman_core.c $(PULSAR_DIR)/src/pbit_core.c hologlyph_grp1_cli.c -o hologlyph_grp1_gcc_o0 && \
	gcc   -O3 -march=native -std=c11 -Wall -Wextra -Werror -Wno-stringop-overread -Wno-stringop-overflow -ffp-contract=off -I$(PULSAR_DIR)/include hologlyph_grp1_core.c $(PULSAR_DIR)/src/highwayman_core.c $(PULSAR_DIR)/src/pbit_core.c hologlyph_grp1_cli.c -o hologlyph_grp1_gcc_o3 && \
	clang -O3 -march=native -std=c11 -Wall -Wextra -Werror -ffp-contract=off -I$(PULSAR_DIR)/include hologlyph_grp1_core.c $(PULSAR_DIR)/src/highwayman_core.c $(PULSAR_DIR)/src/pbit_core.c hologlyph_grp1_cli.c -o hologlyph_grp1_clang_o3 && \
	clang -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -std=c11 -Wall -Wextra -Werror -ffp-contract=off -I$(PULSAR_DIR)/include hologlyph_grp1_core.c $(PULSAR_DIR)/src/highwayman_core.c $(PULSAR_DIR)/src/pbit_core.c hologlyph_grp1_cli.c -o hologlyph_grp1_asan && \
	clang --target=wasm32 -O3 -msimd128 -mbulk-memory -fno-builtin -nostdlib -ffp-contract=off -Wall -Wextra -Werror -I$(PULSAR_DIR)/include -Wl,--no-entry -Wl,--export-dynamic -Wl,--gc-sections hologlyph_grp1_core.c $(PULSAR_DIR)/src/highwayman_core.c $(PULSAR_DIR)/src/pbit_core.c -o ../wasm/hologlyph_grp1.wasm && \
	gcc   -O0 -std=c11 -Wall -Wextra -Werror -ffp-contract=off hyperglyph_4d_cpu.c -o hyperglyph_4d_cpu_gcc_o0 && \
	gcc   -O3 -std=c11 -Wall -Wextra -Werror -ffp-contract=off -fopenmp hyperglyph_4d_cpu.c -o hyperglyph_4d_cpu_gcc_o3 && \
	clang -O3 -std=c11 -Wall -Wextra -Werror -ffp-contract=off hyperglyph_4d_cpu.c -o hyperglyph_4d_cpu_clang_o3 && \
	clang -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -std=c11 -Wall -Wextra -Werror -ffp-contract=off hyperglyph_4d_cpu.c -o hyperglyph_4d_cpu_asan && \
	gcc   -O0 -std=c11 -Wall -Wextra -Werror -ffp-contract=off -I. -I$(PULSAR_DIR)/include hyperglyph_superqr_cli.c hyperglyph_superqr_core.c $(PULSAR_DIR)/src/highwayman_core.c $(PULSAR_DIR)/src/pbit_core.c -o hyperglyph_superqr_gcc_o0 && \
	gcc   -O3 -std=c11 -Wall -Wextra -Werror -Wno-stringop-overread -Wno-stringop-overflow -ffp-contract=off -I. -I$(PULSAR_DIR)/include hyperglyph_superqr_cli.c hyperglyph_superqr_core.c $(PULSAR_DIR)/src/highwayman_core.c $(PULSAR_DIR)/src/pbit_core.c -o hyperglyph_superqr_gcc_o3 && \
	clang -O3 -std=c11 -Wall -Wextra -Werror -ffp-contract=off -I. -I$(PULSAR_DIR)/include hyperglyph_superqr_cli.c hyperglyph_superqr_core.c $(PULSAR_DIR)/src/highwayman_core.c $(PULSAR_DIR)/src/pbit_core.c -o hyperglyph_superqr_clang_o3 && \
	clang -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -std=c11 -Wall -Wextra -Werror -ffp-contract=off -I. -I$(PULSAR_DIR)/include hyperglyph_superqr_cli.c hyperglyph_superqr_core.c $(PULSAR_DIR)/src/highwayman_core.c $(PULSAR_DIR)/src/pbit_core.c -o hyperglyph_superqr_asan && \
	clang --target=wasm32 -O3 -msimd128 -mbulk-memory -fno-builtin -nostdlib -ffp-contract=off -Wall -Wextra -Werror -I. -I$(PULSAR_DIR)/include -Wl,--no-entry -Wl,--export-dynamic -Wl,--gc-sections hyperglyph_superqr_core.c $(PULSAR_DIR)/src/highwayman_core.c $(PULSAR_DIR)/src/pbit_core.c -o ../wasm/hyperglyph_superqr.wasm && \
	gcc   -O0 -std=c11 -Wall -Wextra -Werror -ffp-contract=off omniglyph_nd_cpu.c -o omniglyph_nd_cpu_gcc_o0 && \
	gcc   -O3 -std=c11 -Wall -Wextra -Werror -ffp-contract=off -fopenmp omniglyph_nd_cpu.c -o omniglyph_nd_cpu_gcc_o3 && \
	clang -O3 -std=c11 -Wall -Wextra -Werror -ffp-contract=off omniglyph_nd_cpu.c -o omniglyph_nd_cpu_clang_o3 && \
	clang -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -std=c11 -Wall -Wextra -Werror -ffp-contract=off omniglyph_nd_cpu.c -o omniglyph_nd_cpu_asan && \
	gcc   -O0 -std=c11 -Wall -Wextra -Werror -ffp-contract=off -I. -I$(PULSAR_DIR)/include omniglyph_ultraqr_cli.c omniglyph_ultraqr_core.c $(PULSAR_DIR)/src/highwayman_core.c $(PULSAR_DIR)/src/pbit_core.c -o omniglyph_ultraqr_gcc_o0 && \
	gcc   -O3 -std=c11 -Wall -Wextra -Werror -Wno-stringop-overread -Wno-stringop-overflow -ffp-contract=off -I. -I$(PULSAR_DIR)/include omniglyph_ultraqr_cli.c omniglyph_ultraqr_core.c $(PULSAR_DIR)/src/highwayman_core.c $(PULSAR_DIR)/src/pbit_core.c -o omniglyph_ultraqr_gcc_o3 && \
	clang -O3 -std=c11 -Wall -Wextra -Werror -ffp-contract=off -I. -I$(PULSAR_DIR)/include omniglyph_ultraqr_cli.c omniglyph_ultraqr_core.c $(PULSAR_DIR)/src/highwayman_core.c $(PULSAR_DIR)/src/pbit_core.c -o omniglyph_ultraqr_clang_o3 && \
	clang -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -std=c11 -Wall -Wextra -Werror -ffp-contract=off -I. -I$(PULSAR_DIR)/include omniglyph_ultraqr_cli.c omniglyph_ultraqr_core.c $(PULSAR_DIR)/src/highwayman_core.c $(PULSAR_DIR)/src/pbit_core.c -o omniglyph_ultraqr_asan && \
	clang --target=wasm32 -O3 -msimd128 -mbulk-memory -fno-builtin -nostdlib -ffp-contract=off -Wall -Wextra -Werror -I. -I$(PULSAR_DIR)/include -Wl,--no-entry -Wl,--export-dynamic -Wl,--gc-sections -Wl,--initial-memory=16777216 omniglyph_ultraqr_core.c $(PULSAR_DIR)/src/highwayman_core.c $(PULSAR_DIR)/src/pbit_core.c -o ../wasm/omniglyph_ultraqr.wasm && \
	if command -v nvcc >/dev/null 2>&1; then \
	  nvcc -ccbin $(NVCC_HOST_CC) -O3 -arch=sm_86 --fmad=false -Xcompiler "-Wall -Wextra -Werror -ffp-contract=off" hologlyph_sm86.cu -o hologlyph_sm86 && \
	  nvcc -ccbin $(NVCC_HOST_CC) -O3 -arch=sm_86 --fmad=false -Xcompiler "-Wall -Wextra -Werror -ffp-contract=off" hologlyph_opt_sm86.cu -o hologlyph_opt_sm86 && \
	  nvcc -ccbin $(NVCC_HOST_CC) -O3 -arch=sm_86 --fmad=false -Xcompiler "-Wall -Wextra -Werror -ffp-contract=off" hyperglyph_4d_sm86.cu -o hyperglyph_4d_sm86 && \
	  nvcc -ccbin $(NVCC_HOST_CC) -O3 -arch=sm_86 --fmad=false -Xcompiler "-Wall -Wextra -Werror -ffp-contract=off" omniglyph_nd_sm86.cu -o omniglyph_nd_sm86; \
	fi

verify-v030:
	python3 -B -O experiments/verify_hologlyph_v030.py

verify-v040:
	python3 -B -O experiments/verify_hologlyph_v040.py

verify-v050:
	python3 -B -O experiments/verify_hyperglyph_v050.py

verify-v060:
	python3 -B -O experiments/verify_omniglyph_v060.py

atlas:
	python3 -B -O experiments/generate_hologlyph_64_atlas.py

visualizers:
	python3 -B -O experiments/build_v060_visualizers.py

clean:
	rm -f proofs/lean/*.olean
	rm -f swarmchamber/hologlyph_cpu_* swarmchamber/hologlyph_sm86 swarmchamber/hologlyph_opt_cpu_* swarmchamber/hologlyph_opt_sm86 swarmchamber/hologlyph_grp1_gcc_* swarmchamber/hologlyph_grp1_clang_* swarmchamber/hologlyph_grp1_asan swarmchamber/hyperglyph_4d_cpu_* swarmchamber/hyperglyph_4d_sm86 swarmchamber/hyperglyph_superqr_gcc_* swarmchamber/hyperglyph_superqr_clang_* swarmchamber/hyperglyph_superqr_asan swarmchamber/omniglyph_nd_cpu_* swarmchamber/omniglyph_nd_sm86 swarmchamber/omniglyph_ultraqr_gcc_* swarmchamber/omniglyph_ultraqr_clang_* swarmchamber/omniglyph_ultraqr_asan swarmchamber/*.bin
	rm -rf experiments/__pycache__

.PHONY: laws
laws: laws/h4d_biject256.c laws/h4d_biject256.inc
	@set -eu; d=$$(mktemp -d); trap 'rm -rf "$$d"' EXIT; \
	 cc -std=c11 -Wall -Wextra -Werror -ffp-contract=off -O3 -Ilaws laws/h4d_biject256.c -o "$$d/o3" -lm; \
	 cc -std=c11 -Wall -Wextra -Werror -ffp-contract=off -O0 -Ilaws laws/h4d_biject256.c -o "$$d/o0" -lm; \
	 cc -std=c11 -Wall -Wextra -Werror -ffp-contract=off -O2 -DGLEAN_TRUE -Ilaws laws/h4d_biject256.c -o "$$d/true" -lm; \
	 O3=$$("$$d/o3"); O0=$$("$$d/o0"); TR=$$("$$d/true" 2>"$$d/w.txt"); \
	 test "$$O3" = "$$O0" && test "$$O3" = "$$TR"; \
	 grep -Eq '^[0-9]+ numbers were asked for and 0 of them were wrong$$' "$$d/w.txt"; \
	 echo "$$O3"
