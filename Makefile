CC       ?= clang
ARTHAC   ?= arthac
OPT      ?= o2
LDFLAGS  ?= -fuse-ld=mold
CFLAGS   := -O2 -Wall -Wextra -Werror -std=c11 -I$(CURDIR)/native
LIBS     := -lglfw -lGL -lm -ldl -lpthread

BUILD_DIR := builds
SHIM_OBJ  := $(BUILD_DIR)/artha_gfx_shim.o
SHIM_LIB  := $(BUILD_DIR)/libartha_gfx_shim.a
STDLIB    := $(CURDIR)/src

.PHONY: all shim lib clear triangle cube voxel test-unit test-abi test-integration test-phase2 test-phase3 test-essentials test-voxel bench-build bench-c bench-artha clean

all: clear triangle cube

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

$(SHIM_OBJ): native/artha_gfx_shim.c native/artha_gfx_shim.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c native/artha_gfx_shim.c -o $(SHIM_OBJ)

shim: $(SHIM_OBJ)

$(SHIM_LIB): $(SHIM_OBJ)
	ar rcs $(SHIM_LIB) $(SHIM_OBJ)

lib: $(SHIM_LIB)

clear: $(SHIM_OBJ)
	ARTHA_STDLIB="$(STDLIB)" $(ARTHAC) examples/01_clear/main.artha --opt=$(OPT) --verify-ir --emit-obj -o $(BUILD_DIR)/clear.o
	$(CC) $(LDFLAGS) $(BUILD_DIR)/clear.o $(SHIM_OBJ) $(LIBS) -o $(BUILD_DIR)/clear

triangle: $(SHIM_OBJ)
	ARTHA_STDLIB="$(STDLIB)" $(ARTHAC) examples/02_triangle/main.artha --opt=$(OPT) --verify-ir --emit-obj -o $(BUILD_DIR)/triangle.o
	$(CC) $(LDFLAGS) $(BUILD_DIR)/triangle.o $(SHIM_OBJ) $(LIBS) -o $(BUILD_DIR)/triangle

cube: $(SHIM_OBJ)
	ARTHA_STDLIB="$(STDLIB)" $(ARTHAC) examples/03_cube/main.artha --opt=$(OPT) --verify-ir --emit-obj -o $(BUILD_DIR)/cube.o
	$(CC) $(LDFLAGS) $(BUILD_DIR)/cube.o $(SHIM_OBJ) $(LIBS) -o $(BUILD_DIR)/cube

voxel: $(SHIM_OBJ)
	ARTHA_STDLIB="$(STDLIB)" $(ARTHAC) examples/04_voxel_demo/main.artha --opt=$(OPT) --verify-ir --emit-obj -o $(BUILD_DIR)/voxel.o
	$(CC) $(LDFLAGS) $(BUILD_DIR)/voxel.o $(SHIM_OBJ) $(LIBS) -o $(BUILD_DIR)/voxel

test-voxel: voxel
	AGFX_VOXEL_SMOKE=1 ./$(BUILD_DIR)/voxel

test-unit: $(SHIM_OBJ)
	ARTHA_STDLIB="$(STDLIB)" $(ARTHAC) tests/unit/test_phase2_unit.artha --opt=$(OPT) --verify-ir --emit-obj -o $(BUILD_DIR)/test_phase2_unit.o
	$(CC) $(LDFLAGS) $(BUILD_DIR)/test_phase2_unit.o $(SHIM_OBJ) $(LIBS) -o $(BUILD_DIR)/test_phase2_unit
	./$(BUILD_DIR)/test_phase2_unit

test-abi: $(SHIM_OBJ)
	ARTHA_STDLIB="$(STDLIB)" $(ARTHAC) tests/abi/test_abi.artha --opt=$(OPT) --verify-ir --emit-obj -o $(BUILD_DIR)/test_abi_artha.o
	$(CC) $(CFLAGS) -fsanitize=address,undefined -c tests/abi/test_abi.c -o $(BUILD_DIR)/test_abi_c.o
	$(CC) $(CFLAGS) -fsanitize=address,undefined -c native/artha_gfx_shim.c -o $(BUILD_DIR)/artha_gfx_shim_asan.o
	$(CC) $(LDFLAGS) -fsanitize=address,undefined $(BUILD_DIR)/test_abi_artha.o $(BUILD_DIR)/test_abi_c.o $(BUILD_DIR)/artha_gfx_shim_asan.o $(LIBS) -o $(BUILD_DIR)/test_abi
	./$(BUILD_DIR)/test_abi

test-integration: $(SHIM_OBJ)
	ARTHA_STDLIB="$(STDLIB)" $(ARTHAC) tests/integration/test_phase1.artha --opt=$(OPT) --verify-ir --emit-obj -o $(BUILD_DIR)/test_phase1.o
	$(CC) $(LDFLAGS) $(BUILD_DIR)/test_phase1.o $(SHIM_OBJ) $(LIBS) -o $(BUILD_DIR)/test_phase1
	./$(BUILD_DIR)/test_phase1

test-phase2: $(SHIM_OBJ)
	ARTHA_STDLIB="$(STDLIB)" $(ARTHAC) tests/integration/test_phase2.artha --opt=$(OPT) --verify-ir --emit-obj -o $(BUILD_DIR)/test_phase2.o
	$(CC) $(LDFLAGS) $(BUILD_DIR)/test_phase2.o $(SHIM_OBJ) $(LIBS) -o $(BUILD_DIR)/test_phase2
	./$(BUILD_DIR)/test_phase2

test-phase3: $(SHIM_OBJ)
	ARTHA_STDLIB="$(STDLIB)" $(ARTHAC) tests/integration/test_phase3.artha --opt=$(OPT) --verify-ir --emit-obj -o $(BUILD_DIR)/test_phase3.o
	$(CC) $(LDFLAGS) $(BUILD_DIR)/test_phase3.o $(SHIM_OBJ) $(LIBS) -o $(BUILD_DIR)/test_phase3
	./$(BUILD_DIR)/test_phase3

test-essentials: $(SHIM_OBJ)
	ARTHA_STDLIB="$(STDLIB)" $(ARTHAC) tests/integration/test_api_essentials.artha --opt=$(OPT) --verify-ir --emit-obj -o $(BUILD_DIR)/test_api_essentials.o
	$(CC) $(LDFLAGS) $(BUILD_DIR)/test_api_essentials.o $(SHIM_OBJ) $(LIBS) -o $(BUILD_DIR)/test_api_essentials
	./$(BUILD_DIR)/test_api_essentials

bench-build: $(SHIM_OBJ)
	$(CC) -O3 -march=skylake -Wall -Wextra -Werror -std=c11 -I$(CURDIR)/native benchmarks/ref_c_gl/bench_all.c $(SHIM_OBJ) $(LDFLAGS) $(LIBS) -o $(BUILD_DIR)/bench_c_gl
	ARTHA_STDLIB="$(STDLIB)" $(ARTHAC) benchmarks/artha/bench_all.artha --opt=o3 --target-cpu=skylake --verify-ir --emit-obj -o $(BUILD_DIR)/bench_artha.o
	$(CC) $(LDFLAGS) $(BUILD_DIR)/bench_artha.o $(SHIM_OBJ) $(LIBS) -o $(BUILD_DIR)/bench_artha

bench-c: bench-build
	./$(BUILD_DIR)/bench_c_gl

bench-artha: bench-build
	./$(BUILD_DIR)/bench_artha

clean:
	rm -rf $(BUILD_DIR)
