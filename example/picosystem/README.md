# ShapoGFX demos for the Pimoroni PicoSystem

[PicoSystem](https://shop.pimoroni.com/products/picosystem): RP2040 (two
Cortex-M0+ cores, no FPU, 264 KB RAM), 240x240 ST7789 on SPI, buttons.
Plain Pico SDK projects: the PicoSystem SDK is not used (its 115 KB frame
buffer would leave no room for the renderer).

| Demo | What it shows |
|---|---|
| [demo3d](demo3d/) | The scenes of `example/common/demo3d/`, streamed to the panel in 8-row strips by both cores. Any button goes on to the next scene. 7 to 11 fps |

## Build and write

With the Pico SDK 2.3 or later (`$PICO_SDK_PATH`, default `~/pico/pico-sdk`):

```sh
cd demo3d
./build.sh     # build/demo3d.uf2
./flash.sh     # through a CMSIS-DAP probe (Debugprobe) on the SWD pins, OpenOCD
./rtt.sh 20    # the log for 20 seconds (SEGGER RTT through the probe)
```

Or hold X while switching the PicoSystem on and copy `build/demo3d.uf2` to
the drive that appears.

## Settings of demo3d

- `SHAPOGFX3D_FIXED_POINT=1`: the vertex stage and the primitive setup in
  integers. The scenes' shaders stay float (the SDK's ROM routines, with
  `PICO_FLOAT_IN_RAM=1`).
- All of the renderer's code in RAM (`PICOSYSTEM_CODE_IN_RAM`); the scenes'
  code, meshes and textures in flash.
- An 80 KB arena with `SHAPOGFX3D_COMPACT_RECORDS=2` (the scenes use up to
  70 KB) and a ring of 6 strips of 8 rows (23 KB).
- 250 MHz at 1.20 V, the panel at 62.5 MHz.
