#include <string>
#include <unordered_map>
#include <vector>

#include "Display.h"
#include "Transfer.h"

#ifdef GLIM_HAS_PRIMARY_SELECTION
#include <wayland-client.h>

#include "primary-selection-unstable-v1-client-protocol.h"
#endif

namespace glim::shell::detail {

#ifdef GLIM_HAS_PRIMARY_SELECTION
namespace {

// The seat's primary selection, the clipboard's twin: the offer holding
// it, each offer's types, and our own source while we own it.
struct Primary {
  zwp_primary_selection_device_v1* device = nullptr;
  zwp_primary_selection_offer_v1* selection = nullptr;
  std::unordered_map<zwp_primary_selection_offer_v1*, std::vector<std::string>> types;
  zwp_primary_selection_source_v1* source = nullptr;
  std::string owned;
};

thread_local Primary gPrimary;

void dropOffer(zwp_primary_selection_offer_v1* offer) {
  if (!offer) return;
  gPrimary.types.erase(offer);
  zwp_primary_selection_offer_v1_destroy(offer);
}

void offerType(void*, zwp_primary_selection_offer_v1* offer, const char* type) {
  gPrimary.types[offer].emplace_back(type);
}

const zwp_primary_selection_offer_v1_listener kOfferListener = [] {
  zwp_primary_selection_offer_v1_listener l{};
  l.offer = offerType;
  return l;
}();

void deviceOffer(void*, zwp_primary_selection_device_v1*, zwp_primary_selection_offer_v1* offer) {
  zwp_primary_selection_offer_v1_add_listener(offer, &kOfferListener, nullptr);
}
void deviceSelection(
  void*, zwp_primary_selection_device_v1*, zwp_primary_selection_offer_v1* offer
) {
  if (gPrimary.selection != offer) dropOffer(gPrimary.selection);
  gPrimary.selection = offer;
}

const zwp_primary_selection_device_v1_listener kDeviceListener = [] {
  zwp_primary_selection_device_v1_listener l{};
  l.data_offer = deviceOffer;
  l.selection = deviceSelection;
  return l;
}();

void sourceSend(void*, zwp_primary_selection_source_v1*, const char*, int32_t fd) {
  sendText(fd, gPrimary.owned);
}
void sourceCancelled(void*, zwp_primary_selection_source_v1* source) {
  if (source == gPrimary.source) {
    gPrimary.source = nullptr;
    gPrimary.owned.clear();
  }
  zwp_primary_selection_source_v1_destroy(source);
}

const zwp_primary_selection_source_v1_listener kSourceListener = [] {
  zwp_primary_selection_source_v1_listener l{};
  l.send = sourceSend;
  l.cancelled = sourceCancelled;
  return l;
}();

bool ensureDevice() {
  Wayland& wl = wayland();
  if (gPrimary.device) return true;
  if (!wl.display || !wl.primarySelections || !wl.seat) return false;
  gPrimary.device =
    zwp_primary_selection_device_manager_v1_get_device(wl.primarySelections, wl.seat);
  zwp_primary_selection_device_v1_add_listener(gPrimary.device, &kDeviceListener, nullptr);
  wl_display_roundtrip(wl.display);
  return true;
}

}  // namespace

void primarySelectionDisconnect() {
  dropOffer(gPrimary.selection);
  if (gPrimary.source) zwp_primary_selection_source_v1_destroy(gPrimary.source);
  if (gPrimary.device) zwp_primary_selection_device_v1_destroy(gPrimary.device);
  gPrimary = {};
}

ClipboardText readPrimarySelection() {
  if (!ensureDevice()) return {};
  // Our own selection: reading it through the compositor would wait on us.
  if (gPrimary.source) {
    return {gPrimary.owned.empty() ? ClipboardStatus::Empty : ClipboardStatus::Ok, gPrimary.owned};
  }
  const auto found = gPrimary.types.find(gPrimary.selection);
  const char* type = found == gPrimary.types.end() ? nullptr : textType(found->second);
  if (!type) return {ClipboardStatus::Empty, {}};
  return receiveText([&](int fd) {
    zwp_primary_selection_offer_v1_receive(gPrimary.selection, type, fd);
  });
}

ClipboardStatus writePrimarySelection(std::string_view text) {
  if (!ensureDevice()) return ClipboardStatus::Unsupported;
  Wayland& wl = wayland();
  zwp_primary_selection_source_v1* source =
    zwp_primary_selection_device_manager_v1_create_source(wl.primarySelections);
  for (const char* type : textTypes()) zwp_primary_selection_source_v1_offer(source, type);
  zwp_primary_selection_source_v1_add_listener(source, &kSourceListener, nullptr);
  if (gPrimary.source) zwp_primary_selection_source_v1_destroy(gPrimary.source);
  gPrimary.source = source;
  gPrimary.owned = std::string(text);
  zwp_primary_selection_device_v1_set_selection(gPrimary.device, source, wl.inputSerial);
  wl_display_flush(wl.display);
  return ClipboardStatus::Ok;
}
#else
void primarySelectionDisconnect() {}

ClipboardText readPrimarySelection() { return {}; }

ClipboardStatus writePrimarySelection(std::string_view) { return ClipboardStatus::Unsupported; }
#endif

}  // namespace glim::shell::detail
