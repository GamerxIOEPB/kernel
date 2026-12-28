# Thin wrappers around tools/campaign.py. All real work is there.
#
# Run from the repository root with `make fuzz`, or from this directory.
#
#   make build   one-time guest build (uses the selected kernel build)
#   make fuzz    campaign (OPS, SEED, CHUNK, AGGRESSIVE=1, ACCEL=tcg|kvm)
#   make run     a single boot window (START, COUNT)
#   make report  rebuild findings/index.md
#   make clean   remove build/ (keeps findings/)
#
# KERNEL_BUILD_DIR selects the kernel build. When empty, campaign.py uses the
# newest release build under the project's build/ directory.

include ../../mk/toolchain.mk

OPS ?= 2000
SEED ?= 1
CHUNK ?= 2000
START ?= 0
COUNT ?= 200
ACCEL ?= auto
AGGRESSIVE ?= 0
FORCE ?= 0
KERNEL_BUILD_DIR ?=

KERNEL_ENV = KERNEL_BUILD_DIR="$(KERNEL_BUILD_DIR)"

.PHONY: build guest fuzz run bisect report clean check triage

build:
	$(KERNEL_ENV) $(PYTHON) tools/campaign.py build \
		$(if $(filter 1,$(FORCE)),--force,)

guest: build

fuzz:
	$(KERNEL_ENV) $(PYTHON) tools/campaign.py campaign --seed $(SEED) \
		--ops $(OPS) --chunk $(CHUNK) --accel $(ACCEL) \
		$(if $(filter 1,$(AGGRESSIVE)),--aggressive,)

run:
	$(KERNEL_ENV) $(PYTHON) tools/campaign.py run --seed $(SEED) \
		--start $(START) --count $(COUNT) --accel $(ACCEL)

bisect:
	$(KERNEL_ENV) $(PYTHON) tools/campaign.py bisect --seed $(SEED) \
		--start $(START) --count $(COUNT) --accel $(ACCEL)

report:
	$(KERNEL_ENV) $(PYTHON) tools/campaign.py report

triage:
	$(PYTHON) tools/selftest_triage.py

check: triage
	$(PYTHON) -c "import ast; ast.parse(open('tools/campaign.py').read())"
	bash -n tools/fuzziso.sh
	$(CC) -fsyntax-only -std=gnu17 -I../.. -I../../user/include \
		-Iguest -Wall -Wextra -Werror guest/fuzzsys.c guest/fuzzops.c

clean:
	rm -rf build
