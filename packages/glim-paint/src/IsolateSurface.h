#pragma once

#include <glim/paint/Scene.h>

namespace glim::paint {

// The local rect an isolated group renders into, one rule for every
// renderer: glass, backdrop and blurred groups pad their own way;
// otherwise explicit bounds, else the content's bounds.
Rect isolateSurface(const Group&);

}  // namespace glim::paint
