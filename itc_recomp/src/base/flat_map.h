// A flat hash map for tables refilled every frame: no allocation once grown.

#pragma once

#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

namespace base {

// A hash map for tables refilled every frame (interpolation's, the kept
// frame's): entries in a
// vector (iterated in insertion order), found through an open-addressed index
// of positions. Clearing keeps the memory, so a frame's inserts don't
// allocate (std::unordered_map allocated a node for each). No erase.
template <typename K, typename V, typename Hash>
class FlatMap {
 public:
  using value_type = std::pair<K, V>;
  using iterator = value_type*;
  using const_iterator = const value_type*;

  V& operator[](const K& key) { return entries_[IndexOf(key)].second; }
  // The entry's place in iteration order, added if missing (places stay until
  // clear: no erase).
  size_t IndexOf(const K& key) {
    if (2 * (entries_.size() + 1) > index_.size()) {
      Grow();
    }
    size_t slot = Probe(key);
    if (index_[slot] < 0) {
      index_[slot] = int32_t(entries_.size());
      entries_.push_back({key, V{}});
      slots_.push_back(uint32_t(slot));
    }
    return size_t(index_[slot]);
  }
  // IndexOf(key), the entry's value then `value`: a new entry built from it
  // in place (one copy, where IndexOf and an assignment default-construct a
  // value, copy that in and copy over it).
  size_t Set(const K& key, const V& value) {
    if (2 * (entries_.size() + 1) > index_.size()) {
      Grow();
    }
    size_t slot = Probe(key);
    if (index_[slot] < 0) {
      index_[slot] = int32_t(entries_.size());
      entries_.emplace_back(key, value);
      slots_.push_back(uint32_t(slot));
    } else {
      entries_[size_t(index_[slot])].second = value;
    }
    return size_t(index_[slot]);
  }
  iterator find(const K& key) {
    if (index_.empty()) {
      return end();
    }
    int32_t i = index_[Probe(key)];
    return i >= 0 ? &entries_[size_t(i)] : end();
  }
  const_iterator find(const K& key) const { return const_cast<FlatMap*>(this)->find(key); }
  size_t count(const K& key) const { return find(key) != end() ? 1 : 0; }
  void clear() {
    for (uint32_t slot : slots_) {
      index_[slot] = -1;
    }
    entries_.clear();
    slots_.clear();
  }
  size_t size() const { return entries_.size(); }
  bool empty() const { return entries_.empty(); }
  iterator begin() { return entries_.data(); }
  iterator end() { return entries_.data() + entries_.size(); }
  const_iterator begin() const { return entries_.data(); }
  const_iterator end() const { return entries_.data() + entries_.size(); }

 private:
  size_t Probe(const K& key) const {
    size_t mask = index_.size() - 1;
    size_t i = (uint64_t(Hash()(key)) * 0x9E3779B97F4A7C15ull) >> shift_;
    while (index_[i] >= 0 && !(entries_[size_t(index_[i])].first == key)) {
      i = (i + 1) & mask;
    }
    return i;
  }
  void Grow() {
    uint32_t bits = index_.empty() ? 6 : 64 - shift_ + 1;
    shift_ = 64 - bits;
    index_.assign(size_t(1) << bits, -1);
    for (size_t e = 0; e < entries_.size(); e++) {
      size_t slot = Probe(entries_[e].first);
      index_[slot] = int32_t(e);
      slots_[e] = uint32_t(slot);
    }
  }
  std::vector<value_type> entries_;
  std::vector<uint32_t> slots_;  // each entry's place in index_
  std::vector<int32_t> index_;   // into entries_, or -1
  uint32_t shift_ = 64;
};

}  // namespace base
