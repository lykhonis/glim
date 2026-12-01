// Example layering rules: each block below breaks one.
#if defined(__ANDROID__)
extern "C" int glim_app_main();
#endif

namespace glim::toolkit {
inline float pad() { return detail::inset(1.f); }
}  // namespace glim::toolkit

namespace glim::app {
namespace toolkit = glim::toolkit;
inline float gap() { return toolkit::detail::gap(); }

struct Plate {
  void paint(Env& e, Sink& sink) const {
    sink.pushGlass(box, 0, 0, 0, 0);
    char label[8];
    std::snprintf(label, sizeof(label), "%d", 1);
    auto key = e.store->get();
  }
};
}  // namespace glim::app
