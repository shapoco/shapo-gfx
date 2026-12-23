# ShapoGFX Specification

The specification is split into chapters under [spec/](spec/):

- [Overview](spec/00_overview.md): goals, source layout, version
- [Configuration](spec/01_configuration.md): compile-time options, ESP-IDF Kconfig, optional features
- [Architecture layer](spec/02_architecture_layer.md): target detection, architecture hooks (RP2 interpolators, word loads, PIE SIMD), platform notes
- [Basic types](spec/03_basic_types.md): pixel formats, colors, cursors, surfaces, the strip queue, geometry, fixed-point numbers, hashes and noise
- [Graphics2D](spec/04_graphics2d.md): the 2D drawing context and the semantics of its calls
- [Fonts](spec/05_fonts.md): GFXfont and LVGL fonts, bundled fonts
- [Vector graphics](spec/06_vector_graphics.md): paths, brushes, strokes, pictures (`vg`)
- [Skeletal animation](spec/07_skeletal_animation.md): armatures and animations (`rig`)
- [Graphics3D](spec/08_graphics3d.md): coordinate system, `math3d.hpp`, data structures, the 3D renderer's API
- [Scene construction](spec/09_scene_construction.md): layers, primitives, shapes, static scenes, lighting, environment mapping, textures, fog, depth maps
- [Custom shaders](spec/10_custom_shaders.md): vertex and span shaders of the 3D renderer, fog over them, reading depth maps
- [Memory management](spec/11_memory_management.md): the arena, render contexts, stack, the memory of the depth features
- [Rendering pipeline](spec/12_rendering_pipeline.md): `beginRender()`, `render()`, fog, depth output, depth of field, streaming, fixed-point vertex stage, placing the rasterization side
- [3D skeletal animation](spec/13_3d_skeletal_animation.md): skinning in the vertex stage, keyframe animation of scenes (`gfx3d::rig`)
- [Tools](spec/14_tools.md): img2cpp, gltf2cpp, dbones2cpp, svg2cpp
- [Tests](spec/15_tests.md): what the test suite checks
