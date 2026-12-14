# WASM build of the shader3d sample (requires Emscripten).
# Output goes to docs/example/shader3d/ so that it can be served as a static page.

EMCC ?= emcc
CXX ?= g++

REPO_ROOT := ../../..
OUT_DIR := $(REPO_ROOT)/docs/example/shader3d
OUT := $(OUT_DIR)/shader3d.wasm

COMMON := $(REPO_ROOT)/example/common/shader3d

SRCS := main.cpp $(wildcard $(COMMON)/*.cpp) $(wildcard $(REPO_ROOT)/src/gfx2d/*.cpp) $(wildcard $(REPO_ROOT)/src/gfx2d/font/*.cpp) $(wildcard $(REPO_ROOT)/src/gfx3d/*.cpp)
HDRS := $(wildcard $(REPO_ROOT)/include/shapoco/gfx2d/*.hpp) \
        $(wildcard $(REPO_ROOT)/include/shapoco/gfx3d/*.hpp) \
        $(wildcard $(COMMON)/*.hpp)

# SHAPOGFX3D_SHADER: what the sample is about
CXXFLAGS := -O2 -std=c++17 -Wall -Wextra -DSHAPOGFX3D_SHADER=1 -I $(REPO_ROOT)/include -I $(COMMON)

EXPORTS := _shader3d_init,_shader3d_frame,_shader3d_get_fb,_shader3d_get_width,_shader3d_get_height,_shader3d_set_screen,_shader3d_pointer_down,_shader3d_pointer_move,_shader3d_pointer_up

.PHONY: all clean serve native

all: $(OUT)

$(OUT): $(SRCS) $(HDRS) Makefile
	$(EMCC) $(CXXFLAGS) $(SRCS) --no-entry -sSTANDALONE_WASM=1 \
		-sEXPORTED_FUNCTIONS=$(EXPORTS) \
		-o $@

# Native build: renders frames to PPM files (see main.cpp)
native: $(SRCS) $(HDRS)
	$(CXX) $(CXXFLAGS) $(SRCS) -o shader3d

clean:
	rm -f $(OUT) shader3d shader3d*.ppm

serve:
	python3 -m http.server -d $(REPO_ROOT)/docs 8000
