#pragma once

// Host loop: shell + paint + toolkit in one place; apps own only states, tree, paint.
#include <glim/math.h>
#include <glim/paint/Context.h>
#include <glim/shell/Event.h>
#include <glim/shell/Window.h>
#if !GLIM_SOFTWARE
#include <glim/gpu/Device.h>
#endif

#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "glim/toolkit/A11y.h"
#include "glim/toolkit/Place.h"
#include "glim/toolkit/Screen.h"
#include "glim/toolkit/State.h"
#include "glim/toolkit/host/Crash.h"
#include "glim/toolkit/host/Power.h"
#include "glim/toolkit/host/SeatView.h"
#include "glim/toolkit/host/Startup.h"
#include "glim/toolkit/host/Telemetry.h"

namespace glim {
namespace toolkit {
namespace host {

struct Config {
  const char* title = "Glim";
  int width = 720;
  int height = 480;
  // macOS modern chrome: hide the system title, extend content under
  // the titlebar, keep traffic lights. The app paints its own bar
  // and empty header areas drag the window (see Host drag strip).
  bool customTitlebar = false;
  // Draggable strip height in logical px from the top edge.
  float titleDragHeight = 52.0f;
  // macOS: false opens with the traffic lights hidden; the app shows
  // them through WindowChrome (Chrome.h).
  bool windowButtons = true;
  // Profiling: replay this input script into the live window, then
  // close it and print a latency report (see Drive.h). The trace path,
  // when set, also gets a Chrome trace of events and paints.
  std::string drive;
  std::string driveTrace;
  StartupUntil startup = StartupUntil::Off;
  PowerPolicy power;
  // Crash capture: a fatal signal writes its report here; the next run
  // hands that report to crashSink (see Crash.h). Empty path: off.
  std::string crashReport;
  CrashSink crashSink;
};

struct Frame {
  paint::Context& context;
  shell::Window& window;
  Vec2 size;
  Rect safeArea;
  float time = 0.f;
#if !GLIM_SOFTWARE
  gpu::Device& device;
#endif
};

// Shell-to-toolkit key mapping. Unmapped keys yield nullopt.
std::optional<Key> mapKey(shell::Key key);

// Hover input between two frames: only the latest move or leave counts,
// so a burst of moves costs one build and one dispatch per frame.
class HoverQueue {
 public:
  void move(Vec2 at);
  void leave();
  // Delivers what is pending; builds only for a move. True when a hover
  // handler ran.
  bool flush(
    Screen& screen, const std::function<std::pair<Block, Box>()>& build, const Engine& engine
  );

 private:
  bool pending_ = false;
  std::optional<Vec2> at_;
};

using Build = std::function<Block(const Engine&)>;
using Record = std::function<void(Frame&, const Block&, const Box&)>;
// A11y publish seam: shells bridge the node map to OS a11y APIs. Null sink
// (default) skips the walk entirely — zero cost when unused.
using A11ySink = std::function<void(const std::vector<A11yNode>& nodes, int focused)>;

// What the loop calls back into the app; every member is optional.
struct Hooks {
  // Paints each frame; null paints the screen with the default focus ring
  // and layers.
  Record record;
  // Per-frame context setup before the default paint (e.g. registering
  // cached images); same hook as TestApp::prepare. Ignored with a record.
  std::function<void(paint::Context&, Store&)> prepare;
  // Native views for Seats; null leaves each a hole (SeatView.h).
  SeatViewFactory seatViews = nullptr;
  // The toolkit's a11y nodes after each build.
  A11ySink a11y;
  // Telemetry is opt-in both ways: the hub keeps a ring to pull from
  // (dashboards), the sink fires per painted frame to push elsewhere.
  TelemetryHub* telemetry = nullptr;
  TelemetrySink telemetrySink;
};

// Runs the app in a window on the caller's Screen, Store and Engine;
// scoped state allocates into the Store where it renders.
int run(
  const Config& config,
  Screen& screen,
  Store& store,
  const Engine& engine,
  Build build,
  Hooks hooks = {}
);

// Getting-started path: the host owns Store, Screen, measuring Engine, and
// the default paint; scoped state allocates into the host Store where it renders.
int run(const Config& config, Build build, Hooks hooks = {});

}  // namespace host
}  // namespace toolkit
}  // namespace glim
