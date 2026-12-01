// The Window contract every shell implements. Each shell compiles this
// against its own Window.h (glim_shell_contract), so a shell that drops or
// changes a member fails to build. Shell-only extras are not listed.
#include <glim/shell/Window.h>

#include <cstdint>
#include <functional>
#include <string>
#include <type_traits>
#include <vector>

namespace glim::shell {
namespace {

template <typename Member, Member>
struct Has : std::true_type {};

using W = Window;

static_assert(std::is_same_v<W::EventCallback, std::function<void(const Event&)>>);
static_assert(std::is_default_constructible_v<W>);
static_assert(!std::is_copy_constructible_v<W> && !std::is_copy_assignable_v<W>);

static_assert(Has<void (W::*)(int, int), &W::setSize>{});
static_assert(Has<void (W::*)(const std::string&), &W::setTitle>{});
static_assert(Has<void (W::*)(bool), &W::setCustomTitlebar>{});
static_assert(Has<void (W::*)(), &W::dragWindow>{});
static_assert(Has<void (W::*)(bool), &W::setWindowButtonsVisible>{});
static_assert(Has<void (W::*)(), &W::center>{});
static_assert(Has<void (W::*)(), &W::show>{});
static_assert(Has<void (W::*)(), &W::hide>{});
static_assert(Has<void (W::*)(), &W::close>{});
static_assert(Has<void (W::*)(W::EventCallback), &W::setEventCallback>{});
static_assert(Has<void (W::*)(void*), &W::attachToScene>{});
static_assert(Has<Vec2 (W::*)() const, &W::size>{});
static_assert(Has<Vec2 (W::*)() const, &W::drawableSize>{});
static_assert(Has<float (W::*)() const, &W::pixelRatio>{});
static_assert(Has<Rect (W::*)() const, &W::safeArea>{});
static_assert(Has<void* (W::*)() const, &W::nativeView>{});
static_assert(Has<void (W::*)(std::uint32_t, SlotNative), &W::attachSlot>{});
static_assert(Has<void (W::*)(std::uint32_t, Rect), &W::positionSlot>{});
static_assert(Has<void (W::*)(std::uint32_t, const SlotFrame&), &W::positionSlot>{});
static_assert(Has<void (W::*)(std::uint32_t), &W::detachSlot>{});
static_assert(Has<void (W::*)(const PresentRequest&, PresentDone), &W::present>{});
static_assert(Has<void (W::*)(), &W::dismissPresented>{});
static_assert(Has<void (W::*)(std::vector<A11yElement>), &W::setA11y>{});
static_assert(Has<void (W::*)(TextInputState), &W::setTextInput>{});
static_assert(Has<void (W::*)(TextInputCallback), &W::setTextInputCallback>{});
static_assert(Has<void (W::*)(A11yPerform), &W::setA11yPerform>{});
static_assert(Has<bool (W::*)() const, &W::a11yActive>{});
static_assert(Has<A11yPrefs (W::*)() const, &W::a11yPrefs>{});
static_assert(Has<std::uint8_t* (W::*)(int, int), &W::mapSoftware>{});
static_assert(Has<void (W::*)(), &W::presentSoftware>{});
static_assert(Has<void (W::*)(const Event&), &W::dispatch>{});

}  // namespace
}  // namespace glim::shell
