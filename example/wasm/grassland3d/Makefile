# WASM build of the grassland3d sample (requires Emscripten).
# Output goes to docs/example/grassland3d/ so that it can be served as a static page.

EMCC ?= emcc
CXX ?= g++

REPO_ROOT := ../../..
OUT_DIR := $(REPO_ROOT)/docs/example/grassland3d
OUT := $(OUT_DIR)/grassland3d.wasm

COMMON := $(REPO_ROOT)/example/common/grassland3d

SRCS := main.cpp $(wildcard $(COMMON)/*.cpp) $(wildcard $(REPO_ROOT)/src/gfx2d/*.cpp) $(wildcard $(REPO_ROOT)/src/gfx2d/font/*.cpp) $(wildcard $(REPO_ROOT)/src/gfx3d/*.cpp)
HDRS := $(wildcard $(REPO_ROOT)/include/shapoco/gfx2d/*.hpp) \
        $(wildcard $(REPO_ROOT)/include/shapoco/gfx3d/*.hpp) \
        $(wildcard $(COMMON)/*.hpp)

# SHAPOGFX3D_SHADER: the lakes are drawn by a span shader (water.cpp)
CXXFLAGS := -O2 -std=c++17 -Wall -Wextra -DSHAPOGFX3D_SHADER=1 -I $(REPO_ROOT)/include -I $(COMMON)

EXPORTS := _grassland3d_init,_grassland3d_frame,_grassland3d_get_fb,_grassland3d_get_width,_grassland3d_get_height,_grassland3d_set_screen,_grassland3d_pointer_down,_grassland3d_pointer_move,_grassland3d_pointer_up

.PHONY: all clean serve native

all: $(OUT)

$(OUT): $(SRCS) $(HDRS) Makefile
	$(EMCC) $(CXXFLAGS) $(SRCS) --no-entry -sSTANDALONE_WASM=1 \
		-sEXPORTED_FUNCTIONS=$(EXPORTS) \
		-o $@

# Native build: renders frames to PPM files (see main.cpp)
native: $(SRCS) $(HDRS)
	$(CXX) $(CXXFLAGS) $(SRCS) -o grassland3d

clean:
	rm -f $(OUT) grassland3d grassland3d*.ppm

serve:
	python3 -m http.server -d $(REPO_ROOT)/docs 8000
