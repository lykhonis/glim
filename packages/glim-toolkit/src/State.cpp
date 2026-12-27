#include "glim/toolkit/State.h"

#include <utility>

namespace glim {
namespace toolkit {

std::string detail::autoKey(const std::string& key) {
  std::string k = "#auto/";
  for (int p : AutoCtx::path()) {
    k += std::to_string(p);
    k += '/';
  }
  k += key;
  return k;
}

Store::Store() : revision_(std::make_shared<std::atomic<std::uint64_t>>(0)) {}
Store::~Store() = default;
Store::Store(Store&&) = default;
Store& Store::operator=(Store&&) = default;

void Store::Watch::reset() {
  // Erasing a step can destroy its captures, which may own other
  // Watches that reset into the same maps: take it out first.
  ValueStep dropped;
  if (auto s = state_.lock()) {
    if (current(*s)) {
      auto it = s->watched.find(id_);
      if (it != s->watched.end()) {
        dropped = std::move(it->second);
        s->watched.erase(it);
      }
      s->tokens.erase(id_);
    }
  }
  state_.reset();
  id_ = 0;
  token_ = 0;
}

bool Store::Watch::live() const {
  if (auto s = state_.lock()) return current(*s) && s->watched.count(id_) != 0;
  return false;
}

bool Store::Watch::current(const WatchState& s) const {
  auto it = s.tokens.find(id_);
  return it != s.tokens.end() && it->second == token_;
}

void Store::stepValues(float now) {
  if (!watchState_) return;
  auto& watched = watchState_->watched;
  std::vector<std::pair<std::uint32_t, ValueStep>> active;
  active.reserve(watched.size());
  for (auto& [id, fn] : watched) active.emplace_back(id, fn);
  std::vector<std::uint32_t> done;
  for (auto& [id, fn] : active) {
    if (watched.find(id) == watched.end()) continue;
    if (!fn(now)) done.push_back(id);
  }
  for (auto id : done) {
    watched.erase(id);
    watchState_->tokens.erase(id);
  }
}

Store::Watch Store::arm(std::uint32_t id, ValueStep step) {
  auto s = watchState();
  const std::uint32_t token = s->next.fetch_add(1);
  // The replaced step dies last, after the new token is current, so
  // its captured Watches see themselves stale and erase nothing.
  ValueStep replaced;
  ValueStep& slot = s->watched[id];
  replaced.swap(slot);
  slot = std::move(step);
  s->tokens[id] = token;
  return Watch(std::move(s), id, token);
}

const std::shared_ptr<Store::WatchState>& Store::watchState() {
  if (!watchState_) watchState_ = std::make_shared<WatchState>();
  return watchState_;
}

std::uint32_t Store::nextId() { return watchState()->next.fetch_add(1); }

std::shared_ptr<void> Store::cellAt(const std::string& key, const std::type_info& type) const {
  const auto it = slots_.find(key);
  if (it == slots_.end()) return nullptr;
  assert(it->second.type && *it->second.type == type);
  static_cast<void>(type);
  return it->second.ptr;
}

void Store::keep(const std::string& key, std::shared_ptr<void> cell, const std::type_info& type) {
  slots_.emplace(key, Slot{std::move(cell), &type});
}

}  // namespace toolkit
}  // namespace glim
