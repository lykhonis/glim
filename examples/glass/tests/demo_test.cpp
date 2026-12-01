#include <glim/shell/Event.h>

#include <cassert>
#include <cstdlib>
#include <iostream>

#include "Demo.h"
#include "glim/toolkit/host/Host.h"

// Escape reaches the demo's root as Cancel and flips the flat look;
// other keys leave it.
int main() {
  using namespace glim::toolkit;
  Store store;
  Engine e;
  e.store = store;
  const State<bool> flat = rootScope(e).state("flat", false);
  const auto escape = host::mapKey(glim::shell::Key::Escape);
  assert(escape);
  Screen screen;
  const auto press = [&](Key k) {
    const Block tree = glassRoot(flat);
    const Box box = e.place(tree, {0, 720, 0, 480});
    screen.key(tree, box, k, e);
  };
  press(*escape);
  assert(*flat);
  press(Key::Right);
  assert(*flat);
  press(*escape);
  assert(!*flat);
  std::cout << "glass demo ok\n";
  return EXIT_SUCCESS;
}
