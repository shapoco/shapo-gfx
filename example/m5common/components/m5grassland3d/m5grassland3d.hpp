#ifndef M5GRASSLAND3D_HPP
#define M5GRASSLAND3D_HPP

// grassland3d on M5Stack devices: brings the board up with M5Unified and
// runs the frame loop. The scene is example/common/grassland3d/; each
// project under example/m5*/grassland3d/ only chooses the configuration.
//
// The scene is kept in two copies: while core1 draws the frame presented
// (render context 1), core0 builds the next one, then joins the drawing
// (context 0). A frame is drawn in strips of rows, each taken by whichever
// core is free; a core draws into one of its two buffers while its previous
// strip goes out to the panel through the PPA. The last strip of each core
// is left in flight across the frame boundary. The picture shows the touch
// one frame later than without the pipeline.

namespace m5grassland3d {

struct Config {
  const char *name;      // for the serial log
  int rotation;          // of M5.Display: 0 or 2 (the PPA output turns the frame)
  int stripH;            // frame rows per strip
  bool touchRotate180;   // the touch panel reports coordinates turned by 180 degrees
  int internalArenaBytes;  // of each of the two renderer arenas in internal RAM (0: large ones in PSRAM)
  float frameBudget;     // seconds per frame the grass detail adapts to (0: none)
};

// Never returns
void run(const Config &cfg);

}  // namespace m5grassland3d

#endif
