// The public headers must compile after the macros that Arduino cores and
// libraries define (Arduino.h is included before anything a sketch includes,
// so the order of the includes cannot avoid a collision). Each macro expands
// to what cannot be compiled: this file builds only if no header uses the name.
// Nothing runs here.

// What the headers include, first: only the names of ShapoGFX are checked
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <new>
#include <type_traits>
#include <utility>

#define COLLIDES ) ShapoGFX_uses_a_name_that_Arduino_defines_as_a_macro (

// Constants of the cores
#define DEFAULT COLLIDES
#define EXTERNAL COLLIDES
#define INTERNAL COLLIDES
#define HIGH COLLIDES
#define LOW COLLIDES
#define INPUT COLLIDES
#define OUTPUT COLLIDES
#define INPUT_PULLUP COLLIDES
#define INPUT_PULLDOWN COLLIDES
#define OPEN_DRAIN COLLIDES
#define CHANGE COLLIDES
#define FALLING COLLIDES
#define RISING COLLIDES
#define DISABLED COLLIDES
#define ENABLED COLLIDES
#define LSBFIRST COLLIDES
#define MSBFIRST COLLIDES
#define SERIAL COLLIDES
#define DISPLAY COLLIDES
#define DEC COLLIDES
#define HEX COLLIDES
#define OCT COLLIDES
#define BIN COLLIDES
#define PI COLLIDES
#define HALF_PI COLLIDES
#define TWO_PI COLLIDES
#define DEG_TO_RAD COLLIDES
#define RAD_TO_DEG COLLIDES
#define EULER COLLIDES
#define EPS COLLIDES
// Function-like macros of the cores
#define F(x) COLLIDES
#define bit(x) COLLIDES
#define bitRead(x, n) COLLIDES
#define bitSet(x, n) COLLIDES
#define bitClear(x, n) COLLIDES
#define bitWrite(x, n, v) COLLIDES
#define lowByte(x) COLLIDES
#define highByte(x) COLLIDES
#define sq(x) COLLIDES
#define radians(x) COLLIDES
#define degrees(x) COLLIDES
#define constrain(x, a, b) COLLIDES
#define interrupts() COLLIDES
#define noInterrupts() COLLIDES
// Of the libraries Keyboard and Firmata
#define SHIFT COLLIDES

#include "shapoco/gfx2d/compressed.hpp"
#include "shapoco/gfx2d/fixed.hpp"
#include "shapoco/gfx2d/fonts.hpp"
#include "shapoco/gfx2d/gfx2d.hpp"
#include "shapoco/gfx2d/lvfonts.hpp"
#include "shapoco/gfx2d/math2d.hpp"
#include "shapoco/gfx2d/noise.hpp"
#include "shapoco/gfx2d/pixel.hpp"
#include "shapoco/gfx2d/rig.hpp"
#include "shapoco/gfx2d/strip_queue.hpp"
#include "shapoco/gfx2d/surface_alloc.hpp"
#include "shapoco/gfx2d/vg.hpp"
#include "shapoco/gfx3d/gfx3d.hpp"
#include "shapoco/gfx3d/math3d.hpp"
#include "shapoco/gfx3d/rig.hpp"
#include "shapoco/gfx3d/scalar.hpp"
#include "shapoco/gfx3d/shader.hpp"
