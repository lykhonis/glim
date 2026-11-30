#include "Classic.h"

#include <optional>
#include <sstream>
#include <utility>
#include <vector>

#include "Desktop.h"
#include "Dock.h"
#include "Notes.h"
#include "glim/toolkit/host/Host.h"

namespace glim::classic {

using namespace toolkit;

namespace {

State<bool> running(Scope app, const DockApp& a) {
  return app.state("dock/running/" + a.name, a.runningAtStart);
}

Engine engineFor(Store& store) {
  Engine e = host::measureEngine();
  e.store = store;
  return e;
}

}  // namespace

Block classicTree(Scope app, Vec2 screen) {
  State<TextEdit> title = app.state("notes/title", TextEdit{});
  State<TextEdit> body = app.state("notes/body", TextEdit{});
  State<std::optional<Note>> saved =
    app.state("notes/saved", std::optional<Note>{});
  const Note now{title->text, body->text};

  const std::vector<DockApp>& apps = dockApps();
  std::vector<DockIconView> icons;
  for (const DockApp& a : apps) icons.push_back({a, *running(app, a)});
  State<std::optional<float>> pointer =
    app.state("dock/pointer", std::optional<float>{});

  return desktop({
    .screen = screen,
    .notes =
      {
        .title = title,
        .body = body,
        .password = app.state("notes/password", TextEdit{}),
        .status = noteStatus(now, *saved),
        .save = [saved, now] { saved = now; },
      },
    .dock =
      {
        .screen = screen,
        .layout = dockLayout(apps.size(), screen.x / 2, *pointer, {}),
        .icons = std::move(icons),
        .pointer = pointer,
        .launch = [app](std::size_t i
                  ) { running(app, dockApps()[i]) = true; },
      },
  });
}

std::string classicDump(Store& store, Vec2 screen) {
  Engine e = engineFor(store);
  Block tree = classicTree(rootScope(e), screen);
  Box box = e.place(tree, {0, screen.x, 0, screen.y});
  std::ostringstream os;
  dump(os, tree, box, e);
  return os.str();
}

std::string classicA11yDump(Store& store, Vec2 screen) {
  Engine e = engineFor(store);
  Block tree = classicTree(rootScope(e), screen);
  Box box = e.place(tree, {0, screen.x, 0, screen.y});
  std::ostringstream os;
  dumpA11y(os, a11yNodes(tree, box, e));
  return os.str();
}

void paintClassicScene(
  paint::Context& ctx, host::LayerFeed& feed, Store& store
) {
  Engine e = engineFor(store);
  Block tree = classicTree(rootScope(e), ctx.size());
  Box box = e.place(tree, {0, ctx.size().x, 0, ctx.size().y});
  host::paintScreen(ctx, tree, box, e, feed, -1, false);
}

}  // namespace glim::classic
