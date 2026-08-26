// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <stddef.h>
#include <stdint.h>
#include <string.h>

// Retains partial non-blocking writes so PhoneAPI stream bytes are never
// discarded merely because UART or TCP has temporary backpressure.
template <size_t Capacity> class ByteRelayBuffer {
  public:
    static_assert(Capacity > 0, "relay buffer must not be empty");

    bool empty() const { return size_ == 0; }
    size_t size() const { return size_; }
    size_t free() const { return Capacity - size_; }
    const uint8_t *data() const { return bytes_; }

    size_t append(const uint8_t *source, size_t length)
    {
        if (source == nullptr || length == 0 || free() == 0) {
            return 0;
        }
        const size_t accepted = length < free() ? length : free();
        memcpy(bytes_ + size_, source, accepted);
        size_ += accepted;
        return accepted;
    }

    void consume(size_t length)
    {
        if (length >= size_) {
            size_ = 0;
            return;
        }
        memmove(bytes_, bytes_ + length, size_ - length);
        size_ -= length;
    }

    void clear() { size_ = 0; }

  private:
    uint8_t bytes_[Capacity] = {};
    size_t size_ = 0;
};
