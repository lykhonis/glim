#pragma once

#include <glim/shell/Clipboard.h>
#include <glim/shell/TextKeys.h>

#include <string_view>

struct wl_display;
struct wl_registry;
struct wl_surface;
struct wl_compositor;
struct wl_shm;
struct wl_seat;
struct wl_pointer;
struct wl_output;
struct xdg_wm_base;
struct wp_viewporter;
struct wl_data_device_manager;
#ifdef GLIM_HAS_FRACTIONAL_SCALE
struct wp_fractional_scale_manager_v1;
#endif
#ifdef GLIM_HAS_TEXT_INPUT_V3
struct zwp_text_input_manager_v3;
#endif
#ifdef GLIM_HAS_PRIMARY_SELECTION
struct zwp_primary_selection_device_manager_v1;
#endif

namespace glim::shell {

class Window;

namespace detail {

struct Wayland {
  wl_display* display = nullptr;
  wl_registry* registry = nullptr;
  wl_compositor* compositor = nullptr;
  xdg_wm_base* wm = nullptr;
  wl_shm* shm = nullptr;
  wl_seat* seat = nullptr;
  wl_pointer* pointer = nullptr;
  wl_output* output = nullptr;
  wp_viewporter* viewporter = nullptr;
  wl_data_device_manager* dataDevices = nullptr;
  // The latest input event's serial; setting the selection needs one.
  unsigned inputSerial = 0;
#ifdef GLIM_HAS_FRACTIONAL_SCALE
  wp_fractional_scale_manager_v1* fractional = nullptr;
#endif
#ifdef GLIM_HAS_TEXT_INPUT_V3
  zwp_text_input_manager_v3* textInputs = nullptr;
#endif
#ifdef GLIM_HAS_PRIMARY_SELECTION
  zwp_primary_selection_device_manager_v1* primarySelections = nullptr;
#endif
  int outputScale = 1;
  bool connected = false;
};

Wayland& wayland();
bool waylandConnect();
void waylandDisconnect();
void waylandFlush();
int waylandFd();
void waylandDispatchPending();
bool waylandPrepareRead();
void waylandCancelRead();
int waylandReadEvents();

// Drop the seat's keyboard, text input and selections before their managers
// and seat go.
void keyboardDisconnect();
void textInputDisconnect();
void clipboardDisconnect();
void primarySelectionDisconnect();

// The seat's keyboard: its keymap, modifiers and focused window. A seat
// loses and regains its keyboard as keyboards come and go.
void keyboardCapability(wl_seat*, bool present);
bool shiftHeld();

// The focused field's edits from keys; false when the chord is not one.
bool textKeyDown(const TextKeyChord&);
// A middle press at a window point pastes the primary selection there once
// the press has focused a field under it.
void pastePrimaryAt(float x, float y);

// The seat's primary selection (middle-click paste), the clipboard's twin.
ClipboardText readPrimarySelection();
ClipboardStatus writePrimarySelection(std::string_view text);

void registerSurface(wl_surface*, Window*);
void unregisterSurface(wl_surface*);
Window* windowFromSurface(wl_surface*);

}  // namespace detail
}  // namespace glim::shell
