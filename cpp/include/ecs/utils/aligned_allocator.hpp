#pragma once

#include <cstddef>
#include <limits>
#include <new>

namespace compecs {

template <typename E, std::size_t BYTE_ALIGN = std::hardware_destructive_interference_size>
class AlignedAllocator {
    static_assert(alignof(E) <= BYTE_ALIGN, "Aligned to a value smaller than element");
    static_assert((BYTE_ALIGN & (BYTE_ALIGN - 1)) == 0, "Alignment must be a power of two");

   public:
    using value_type = E;
    static constexpr std::align_val_t ALIGNMENT{BYTE_ALIGN};

    AlignedAllocator() noexcept {};

    template <typename T>
    AlignedAllocator(const AlignedAllocator<T, BYTE_ALIGN>&) noexcept {}

    template <typename T>
    inline bool operator==(const AlignedAllocator<T, BYTE_ALIGN>&) const noexcept {
        return true;
    }

    template <typename T>
    inline bool operator!=(const AlignedAllocator<T, BYTE_ALIGN>&) const noexcept {
        return false;
    }

    // Uses the aligned operator new (C++17) so it works on any platform and with any power of two
    // alignment, posix_memalign was POSIX only and refused alignments below sizeof(void*)
    inline value_type* allocate(const std::size_t n) const {
        if (n > std::numeric_limits<std::size_t>::max() / sizeof(E)) {
            throw std::bad_array_new_length();
        }
        return static_cast<value_type*>(::operator new(sizeof(E) * n, ALIGNMENT));
    }

    // We need to implement a rebind as our Allocator isn't only templated by type
    // So we need to explicitly tell it how to rebind the allocator to a different type
    template <typename U>
    struct rebind {
        using other = AlignedAllocator<U, BYTE_ALIGN>;
    };

    inline void deallocate(value_type* ptr, std::size_t) const noexcept {
        ::operator delete(ptr, ALIGNMENT);
    }
};

}  // namespace compecs
