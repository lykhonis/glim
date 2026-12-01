#pragma once

// How every renderer runs a Gaussian blur of sigma device px, so a sigma
// means the same on the CPU and the GPU.

#include <cmath>

namespace glim::paint {

// Below this a blur leaves the image as it is.
inline constexpr float kMinBlurSigmaPx = 0.45f;

// Wide blurs run on an image this many times smaller, then scale back up.
inline int blurDownscale(float sigmaPx) {
  if (sigmaPx >= 18.f) {
    return 4;
  }
  return sigmaPx >= 3.f ? 2 : 1;
}

// How far past its edge a blurred region reads: three sigmas.
inline int blurReachPx(float sigmaPx) {
  return sigmaPx < kMinBlurSigmaPx ? 0 : static_cast<int>(std::ceil(3.f * sigmaPx));
}

}  // namespace glim::paint
