#pragma once

#include <glim/paint/Scene.h>

namespace glim::paint {

// Local units per isolate pixel are 1 / isolateScale.
float isolateScale(const Group&, float pixelRatio);

// The local rect an isolated group renders into, one rule for every
// renderer: glass, backdrop and blurred groups pad their own way;
// otherwise explicit bounds, else the content's bounds, cut to what its
// clips (its own and deeper) let show, on the content's texel grid with
// a texel to spare.
Rect isolateSurface(const Group&, float pixelRatio);

}  // namespace glim::paint
