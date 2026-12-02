// SPDX-License-Identifier: GPL-3.0-or-later
// Guest memory for the x86 core: a flat 32-bit address space made of 4 KB pages.
// Only pages that were mapped exist; touching anything else is a page fault.
#pragma once

#include <cstdint>
#include <algorithm>
#include <cstring>
#include <memory>
#include <unordered_map>
#include <vector>

namespace afu::machine {

// Thrown when the guest touches memory that was never mapped.
struct PageFault {
  uint32_t address;
  bool write;
};

class Memory {
 public:
  static constexpr uint32_t kPageBits = 12;
  static constexpr uint32_t kPageSize = 1u << kPageBits;

  Memory() : pages_(1u << (32 - kPageBits), nullptr) {}

  // Make [address, address+size) usable (zero-filled). Already mapped pages are kept.
  void map(uint32_t address, uint32_t size) {
    for (uint64_t a = address & ~(kPageSize - 1); a < uint64_t(address) + size; a += kPageSize) {
      auto& p = pages_[a >> kPageBits];
      if (!p) { owned_.push_back(std::make_unique<uint8_t[]>(kPageSize)); p = owned_.back().get(); }  // zero-filled
    }
  }
  bool mapped(uint32_t address) const { return pages_[address >> kPageBits] != nullptr; }

  // Make [address, address+size) show the same memory as [source, source+size), the way a
  // video card's 64 KB window shows one bank of its frame buffer. Both must be page aligned
  // and the source must be mapped.
  void alias(uint32_t address, uint32_t source, uint32_t size) {
    for (uint32_t k = 0; k < size; k += kPageSize) {
      uint8_t* src = pages_[(source + k) >> kPageBits];
      if (!src) throw PageFault{source + k, false};
      pages_[(address + k) >> kPageBits] = src;
    }
  }

  // Pointer to the byte at `address` and how many bytes follow on the same page
  // (nullptr if the page is not mapped). Used for fast instruction fetching.
  const uint8_t* direct(uint32_t address, uint32_t& left) const {
    const uint8_t* p = pages_[address >> kPageBits];
    if (!p) { left = 0; return nullptr; }
    left = kPageSize - (address & (kPageSize - 1));
    return p + (address & (kPageSize - 1));
  }

  // Visit every mapped page in address order (for snapshots).
  template <typename Fn>
  void for_each_page(Fn fn) const {
    for (size_t i = 0; i < pages_.size(); ++i)
      if (pages_[i]) fn(uint32_t(i << kPageBits), static_cast<const uint8_t*>(pages_[i]));
  }

  uint8_t read8(uint32_t a) const { return *page(a, false); }
  uint16_t read16(uint32_t a) const {
    if ((a & (kPageSize - 1)) <= kPageSize - 2) { uint16_t v; std::memcpy(&v, page(a, false), 2); return v; }
    return uint16_t(read8(a) | read8(a + 1) << 8);
  }
  uint32_t read32(uint32_t a) const {
    if ((a & (kPageSize - 1)) <= kPageSize - 4) { uint32_t v; std::memcpy(&v, page(a, false), 4); return v; }
    return uint32_t(read16(a)) | uint32_t(read16(a + 2)) << 16;
  }
  uint64_t read64(uint32_t a) const { return uint64_t(read32(a)) | uint64_t(read32(a + 4)) << 32; }

  // Recording what changes (for checking native code against the original): while a journal is
  // set, the first write to each page keeps a copy of that page as it was before.
  using Journal = std::unordered_map<uint32_t, std::unique_ptr<uint8_t[]>>;  // page number -> old contents
  void start_journal(Journal* j) { journal_ = j; }
  void stop_journal() { journal_ = nullptr; }
  bool journaling() const { return journal_ != nullptr; }

  void write8(uint32_t a, uint8_t v) { *page(a, true) = v; }
  void write16(uint32_t a, uint16_t v) {
    if ((a & (kPageSize - 1)) <= kPageSize - 2) { std::memcpy(page(a, true), &v, 2); return; }
    write8(a, uint8_t(v)); write8(a + 1, uint8_t(v >> 8));
  }
  void write32(uint32_t a, uint32_t v) {
    if ((a & (kPageSize - 1)) <= kPageSize - 4) { std::memcpy(page(a, true), &v, 4); return; }
    write16(a, uint16_t(v)); write16(a + 2, uint16_t(v >> 16));
  }
  void write64(uint32_t a, uint64_t v) { write32(a, uint32_t(v)); write32(a + 4, uint32_t(v >> 32)); }

  // Bulk copies between host buffers and guest memory (may cross pages).
  void read(uint32_t a, void* dst, size_t n) const {
    auto* d = static_cast<uint8_t*>(dst);
    while (n) {
      size_t chunk = std::min<size_t>(n, kPageSize - (a & (kPageSize - 1)));
      std::memcpy(d, page(a, false), chunk); a += uint32_t(chunk); d += chunk; n -= chunk;
    }
  }
  void write(uint32_t a, const void* src, size_t n) {
    auto* s = static_cast<const uint8_t*>(src);
    while (n) {
      size_t chunk = std::min<size_t>(n, kPageSize - (a & (kPageSize - 1)));
      std::memcpy(page(a, true), s, chunk); a += uint32_t(chunk); s += chunk; n -= chunk;
    }
  }

 private:
  uint8_t* page(uint32_t a, bool write) const {
    uint8_t* p = pages_[a >> kPageBits];
    if (!p) throw PageFault{a, write};
    if (write && journal_) note(a >> kPageBits, p);
    return p + (a & (kPageSize - 1));
  }
  void note(uint32_t number, const uint8_t* p) const {
    auto [it, added] = journal_->try_emplace(number);
    if (added) {
      it->second = std::make_unique<uint8_t[]>(kPageSize);
      std::memcpy(it->second.get(), p, kPageSize);
    }
  }
  Journal* journal_ = nullptr;
  std::vector<uint8_t*> pages_;                    // page table: null = not mapped
  std::vector<std::unique_ptr<uint8_t[]>> owned_;  // the page storage
};

}  // namespace afu::machine
