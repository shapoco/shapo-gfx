# The README cover animation, docs/image/cover.gif:
#   left half   grassland3d (example/common/grassland3d/), a camera moving forward
#   right half  demorig (example/common/demorig/)
#   front       title.png at the center
#
# Everything is drawn at the output size and kept lossless (PPM, PNG) until the
# GIF, whose palette is made from all the frames (ffmpeg palettegen).
#
#   make            build docs/image/cover.gif
#   make frames     only the composed frames, build/frame/NNN.png
#   make clean      remove build/
#
# The GIF settings below can be overridden: make GIF_COLORS=64 ...
#
# Needs a C++17 compiler and ffmpeg.

CXX ?= g++
FFMPEG ?= ffmpeg

REPO_ROOT := ../../..
OUT := $(REPO_ROOT)/docs/image/cover.gif
BUILD := build

# Output
WIDTH := 480
HEIGHT := 270
FPS := 4
SECONDS := 5
FRAMES := $(shell echo $$(( $(FPS) * $(SECONDS) )))
HALF_W := $(shell echo $$(( $(WIDTH) / 2 )))

# GIF palette and dithering (2026-12-15: 712 KB, PSNR 32.3 dB against the
# frames; 64 colors with bayer_scale=3 made 629 KB at 29.3 dB)
GIF_COLORS := 128
GIF_STATS := full
GIF_DITHER := bayer:bayer_scale=5

# grassland3d: scene time of the first frame (within the first shot, past its
# fade-in), the camera X,Y,Z,YAW,PITCH (meters, degrees) and its velocity
# VX,VY,VZ (meters per second)
GRASS_T0 := 5
GRASS_CAMERA := -140,-3.86,152,295,10
GRASS_VELOCITY := 2.719,0,-1.268

# demorig: scene time of the first frame, zoom and the scene point at the
# center (pixels of the screen at zoom 1)
RIG_T0 := 1
RIG_ZOOM := 1.8
RIG_CENTER := 172 125

CXXFLAGS := -O2 -std=c++17 -Wall -Wextra -I $(REPO_ROOT)/include

LIB2D_SRCS := $(wildcard $(REPO_ROOT)/src/gfx2d/*.cpp) $(wildcard $(REPO_ROOT)/src/gfx2d/font/*.cpp)
LIB3D_SRCS := $(wildcard $(REPO_ROOT)/src/gfx3d/*.cpp)
LIB_HDRS := $(wildcard $(REPO_ROOT)/include/shapoco/gfx2d/*.hpp) \
            $(wildcard $(REPO_ROOT)/include/shapoco/gfx3d/*.hpp)

GRASS_DIR := $(REPO_ROOT)/example/common/grassland3d
GRASS_SRCS := cover_grass.cpp $(wildcard $(GRASS_DIR)/*.cpp) $(LIB2D_SRCS) $(LIB3D_SRCS)
GRASS_HDRS := $(wildcard $(GRASS_DIR)/*.hpp) $(LIB_HDRS)

RIG_DIR := $(REPO_ROOT)/example/common/demorig
RIG_SRCS := cover_rig.cpp $(RIG_DIR)/demorig.cpp $(RIG_DIR)/scene.cpp $(LIB2D_SRCS)
RIG_HDRS := $(wildcard $(RIG_DIR)/*.hpp) $(wildcard $(RIG_DIR)/model/*.hpp) $(LIB_HDRS)

LAST := $(shell printf %03d $$(( $(FRAMES) - 1 )))

.PHONY: all frames clean

all: $(OUT)

frames: $(BUILD)/frame/$(LAST).png

$(BUILD)/cover_grass: $(GRASS_SRCS) $(GRASS_HDRS)
	@mkdir -p $(@D)
	$(CXX) $(CXXFLAGS) -DSHAPOGFX3D_SHADER=1 -I $(GRASS_DIR) $(GRASS_SRCS) -o $@

$(BUILD)/cover_rig: $(RIG_SRCS) $(RIG_HDRS)
	@mkdir -p $(@D)
	$(CXX) $(CXXFLAGS) -I $(RIG_DIR) $(RIG_SRCS) -o $@

# The parameters are a prerequisite through a stamp, so that changing them
# in this Makefile renders again
$(BUILD)/grass/$(LAST).ppm: $(BUILD)/cover_grass Makefile
	@rm -rf $(@D) && mkdir -p $(@D)
	$(BUILD)/cover_grass $(@D)/ $(HALF_W) $(HEIGHT) $(FRAMES) $(FPS) $(GRASS_T0) \
		$(GRASS_CAMERA) $(GRASS_VELOCITY)

$(BUILD)/rig/$(LAST).ppm: $(BUILD)/cover_rig Makefile
	@rm -rf $(@D) && mkdir -p $(@D)
	$(BUILD)/cover_rig $(@D)/ $(HALF_W) $(HEIGHT) $(FRAMES) $(FPS) $(RIG_T0) \
		$(RIG_ZOOM) $(RIG_CENTER)

# Side by side, the title blended over in RGB (gbrp: no trip through YUV)
$(BUILD)/frame/$(LAST).png: $(BUILD)/grass/$(LAST).ppm $(BUILD)/rig/$(LAST).ppm title.png
	@rm -rf $(@D) && mkdir -p $(@D)
	$(FFMPEG) -v error -y \
		-framerate $(FPS) -i $(BUILD)/grass/%03d.ppm \
		-framerate $(FPS) -i $(BUILD)/rig/%03d.ppm \
		-i title.png \
		-filter_complex "[0:v][1:v]hstack=inputs=2,format=gbrp[bg];[2:v]format=gbrap[ti];[bg][ti]overlay=x=(W-w)/2:y=(H-h)/2:format=gbrp,format=rgb24" \
		-start_number 0 $(@D)/%03d.png

$(OUT): $(BUILD)/frame/$(LAST).png
	$(FFMPEG) -v error -y -framerate $(FPS) -i $(BUILD)/frame/%03d.png \
		-filter_complex "split[a][b];[a]palettegen=max_colors=$(GIF_COLORS):stats_mode=$(GIF_STATS)[p];[b][p]paletteuse=dither=$(GIF_DITHER)" \
		-loop 0 $@
	@ls -l $@

clean:
	rm -rf $(BUILD)
