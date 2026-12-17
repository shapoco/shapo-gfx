# WASM build of the demo3d sample (requires Emscripten).
# Output goes to docs/example/demo3d/ so that it can be served as a static page.

EMCC ?= emcc
CXX ?= g++
PYTHON ?= python3

REPO_ROOT := ../../..
OUT_DIR := $(REPO_ROOT)/docs/example/demo3d
OUT := $(OUT_DIR)/demo3d.wasm

COMMON := $(REPO_ROOT)/example/common/demo3d
ASSETS := $(REPO_ROOT)/assets/3d

SRCS := main.cpp $(wildcard $(COMMON)/*.cpp) $(wildcard $(REPO_ROOT)/src/gfx2d/*.cpp) $(wildcard $(REPO_ROOT)/src/gfx2d/font/*.cpp) $(wildcard $(REPO_ROOT)/src/gfx3d/*.cpp)
HDRS := $(wildcard $(REPO_ROOT)/include/shapoco/gfx2d/*.hpp) \
        $(wildcard $(REPO_ROOT)/include/shapoco/gfx3d/*.hpp) \
        $(wildcard $(COMMON)/*.hpp) $(wildcard $(COMMON)/model/*.hpp)

# SHAPOGFX3D_SHADER: the scenes paint with custom shaders
CXXFLAGS := -O2 -std=c++17 -Wall -Wextra -DSHAPOGFX3D_SHADER=1 -I $(REPO_ROOT)/include -I $(COMMON)

EXPORTS := _demo3d_init,_demo3d_frame,_demo3d_get_fb,_demo3d_get_width,_demo3d_get_height,_demo3d_set_screen,_demo3d_pointer_down,_demo3d_pointer_move,_demo3d_pointer_up

.PHONY: all clean serve native model

all: $(OUT)

$(OUT): $(SRCS) $(HDRS) Makefile
	$(EMCC) $(CXXFLAGS) $(SRCS) --no-entry -sSTANDALONE_WASM=1 \
		-sEXPORTED_FUNCTIONS=$(EXPORTS) \
		-o $@

# Native build: renders a frame to a PPM file (see main.cpp)
native: $(SRCS) $(HDRS)
	$(CXX) $(CXXFLAGS) $(SRCS) -o demo3d

# The scenes' models: generate the glTF files and their textures in assets/3d/
# (needs numpy, Pillow and pygltflib) and convert them to the headers in
# example/common/demo3d/model/. Both are kept in the repository; this is for
# after a change of a generator.
model:
	$(PYTHON) $(ASSETS)/plant_by_the_window/make_assets.py $(COMMON)/model/plant_by_the_window_constants.hpp
	$(PYTHON) $(REPO_ROOT)/bin/gltf2cpp --vertex-format packed --namespace plant_by_the_window_model \
		$(ASSETS)/plant_by_the_window/plant_by_the_window.glb $(COMMON)/model/plant_by_the_window.hpp
	$(PYTHON) $(ASSETS)/snowy_mountain/make_assets.py $(COMMON)/model/snowy_mountain_constants.hpp
	$(PYTHON) $(REPO_ROOT)/bin/gltf2cpp --vertex-format packed --namespace snowy_mountain_model \
		$(ASSETS)/snowy_mountain/snowy_mountain.glb $(COMMON)/model/snowy_mountain.hpp
	$(PYTHON) $(ASSETS)/nightmare_city/make_assets.py $(COMMON)/model/nightmare_city_constants.hpp
	$(PYTHON) $(REPO_ROOT)/bin/gltf2cpp --vertex-format packed --namespace nightmare_city_model \
		$(ASSETS)/nightmare_city/nightmare_city.glb $(COMMON)/model/nightmare_city.hpp
	$(PYTHON) $(ASSETS)/arowana/make_assets.py
	$(PYTHON) $(REPO_ROOT)/bin/gltf2cpp --vertex-format packed --namespace arowana_model \
		$(ASSETS)/arowana/arowana.glb $(COMMON)/model/arowana.hpp
	$(PYTHON) $(ASSETS)/arowana_tank/make_assets.py $(COMMON)/model/arowana_tank_constants.hpp
	$(PYTHON) $(REPO_ROOT)/bin/gltf2cpp --vertex-format packed --namespace arowana_tank_model \
		$(ASSETS)/arowana_tank/arowana_tank.glb $(COMMON)/model/arowana_tank.hpp
	$(PYTHON) $(REPO_ROOT)/bin/img2cpp --name watermark --namespace demo3d_model \
		$(REPO_ROOT)/assets/2d/watermark_dark_100.png $(COMMON)/model/watermark.hpp

clean:
	rm -f $(OUT) demo3d demo3d*.ppm

# Serve docs/ over HTTP and open http://localhost:8000/example/demo3d/
# (or use ./launch_web_server.sh in the repository root)
# (fetch() does not work from file://)
serve:
	python3 -m http.server -d $(REPO_ROOT)/docs 8000
