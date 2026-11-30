#include "Classic.h"

#include <optional>
#include <sstream>
#include <utility>
#include <vector>

#include "Desktop.h"
#include "Dock.h"
#include "Menus.h"
#include "Notes.h"
#include "Window.h"
#include "glim/image/Load.h"
#include "glim/toolkit/host/Host.h"
#include "widgets/Look.h"
#include "widgets/Photo.h"

namespace glim::classic {

using namespace toolkit;

namespace {

State<bool> running(Scope app, const DockApp& a) {
  return app.state("dock/running/" + a.name, a.runningAtStart);
}

constexpr const char* kScreenKey = "screen";
constexpr const char* kWallpaperKey = "wallpaper";

// The picture sits next to the example (assets/wallpaper.jpg); a
// missing file leaves the wash.
Photo loadWallpaper(paint::Context& ctx) {
  std::string file = __FILE__;
  file = file.substr(0, file.find_last_of("/\\")) +
         "/../assets/wallpaper.jpg";
  image::Image im;
  if (!image::load(file.c_str(), &im) || im.empty()) return {};
  const std::uint32_t id =
    ctx.addImage(im.width, im.height, im.rgba.data());
  if (id == 0) return {};
  return {id, im.width, im.height, &ctx};
}

Engine engineFor(Store& store) {
  Engine e = host::measureEngine();
  e.store = store;
  return e;
}

}  // namespace

Vec2 screenSize(Scope app) { return *app.state(kScreenKey, kScreen); }

void prepareClassic(paint::Context& ctx, Store& store) {
  State<Vec2> screen = store.state(kScreenKey, kScreen);
  const Vec2 size = ctx.size();
  if (screen->x != size.x || screen->y != size.y) screen = size;
  State<Photo> wallpaper = store.state(kWallpaperKey, Photo{});
  if (wallpaper->owner == &ctx && wallpaper->id != 0 &&
      ctx.images().get(wallpaper->id))
    return;
  wallpaper = loadWallpaper(ctx);
}

Block classicTree(
  Scope app,
  Vec2 screen,
  const host::WindowChrome& chrome,
  const host::EditCommands& edits
) {
  State<TextEdit> title = app.state("notes/title", TextEdit{});
  State<TextEdit> body = app.state("notes/body", TextEdit{});
  State<TextEdit> password = app.state("notes/password", TextEdit{});
  State<std::optional<Note>> saved =
    app.state("notes/saved", std::optional<Note>{});
  const Note now{title->text, body->text};
  State<MenuState> menus = app.state("menus", MenuState{});
  State<bool> about = app.state("about", false);
  const auto run =
    [=, close = chrome.close, pick = edits.pick](MenuCommand c) {
      menus = MenuState{};
      if (const auto a = editAction(c)) {
        if (pick) pick(*a);
        return;
      }
      switch (c) {
        case MenuCommand::About:
          about = true;
          break;
        case MenuCommand::Quit:
          if (close) close();
          break;
        case MenuCommand::NewNote:
          title = TextEdit{};
          body = TextEdit{};
          password = TextEdit{};
          saved = std::nullopt;
          break;
        case MenuCommand::Save:
          saved = now;
          break;
        default:
          break;
      }
    };
  // The edit actions are read only while a menu is open: they ask the
  // clipboard.
  const MenuAbilities can{
    .edits = menus->open && edits.available ? edits.available()
                                            : std::vector<TextAction>{},
    .quit = static_cast<bool>(chrome.close),
  };

  const std::vector<DockApp>& apps = dockApps();
  std::vector<DockIconView> icons;
  for (const DockApp& a : apps) icons.push_back({a, *running(app, a)});
  State<std::optional<float>> pointer =
    app.state("dock/pointer", std::optional<float>{});

  const WindowBounds bounds{
    .screen = screen,
    .size = kNotesSize,
    .top = Look::kMenuBarH,
    .grip = Look::kTitleBarH,
  };
  State<std::optional<Vec2>> placed =
    app.state("notes/at", std::optional<Vec2>{});
  const Vec2 at =
    clampWindow(placed->value_or(windowHome(bounds)), bounds);
  const DockLayout layout =
    dockLayout(apps.size(), screen.x / 2, *pointer, {});
  const Shelf shelf;

  return desktop({
    .screen = screen,
    .wallpaper = *app.state(kWallpaperKey, Photo{}),
    .notes = {
      .title = title,
      .body = body,
      .password = password,
      .status = noteStatus(now, *saved),
      .save = [saved, now] { saved = now; },
      .grab = app.state("notes/grab", Vec2{}),
      .drag = [placed, at, bounds](Vec2 travel
              ) { placed = dragWindow(at, travel, bounds); },
    },
    .menuBar =
      {
        .width = screen.x,
        .menus = menuBarMenus(can),
        .state = *menus,
        .set =
          [menus](MenuState next) {
            if (next != *menus) menus = next;
          },
        .run = run,
      },
    .about = {.open = *about, .close = [about] { about = false; }},
    .windowAt = at,
    .windowButtons = chrome.buttonsVisible,
    .dock =
      {
        .screen = screen,
        .layout = layout,
        .icons = std::move(icons),
        .pointer = pointer,
        .launch = [app](std::size_t i
                  ) { running(app, dockApps()[i]) = true; },
        .mirror = windowMirrorSpot(
          at,
          kNotesSize,
          screen,
          layout,
          shelf,
          shelfFrame(shelf, screen.y)
        ),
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
  prepareClassic(ctx, store);
  Block tree = classicTree(rootScope(e), ctx.size());
  Box box = e.place(tree, {0, ctx.size().x, 0, ctx.size().y});
  host::paintScreen(ctx, tree, box, e, feed, -1, false);
}

}  // namespace glim::classic
