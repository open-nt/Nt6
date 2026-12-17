// MIT License - see LICENSE
#pragma once

#include <qul/global.h>

namespace Qul {
namespace PlatformInterface {

/*!
    \class Qul::PlatformInterface::MemoryAllocator
    \brief An allocator that the platform gives the engine for a kind of memory.

    Platform::PlatformContext::memoryAllocator() returns the allocator for each kind. This class allocates from the
    C heap; a platform derives from it to place a kind of memory elsewhere, such as images in external RAM.

    \differences
    Nt's engine does not ask the platform for allocators yet.
    \enddifferences
*/
struct MemoryAllocator {
    /*!
        The kinds of memory that the engine allocates.

        \value Image The pixels of images.
        \value Font The data of fonts.
        \value Default Any other memory.
        \value Custom Memory of a kind that the platform defines.
    */
    enum AllocationType { Image, Font, Default, Custom };

    /*! Destroys the allocator. */
    virtual ~MemoryAllocator() = default;
    /*! Allocates \a size bytes and returns them, or null if it cannot. The default calls \c std::malloc(). */
    virtual void *allocate(size_t size);
    /*! Frees \a ptr, which allocate() or reallocate() returned. The default calls \c std::free(). */
    virtual void free(void *ptr);
    /*!
        Resizes the memory at \a ptr to \a size bytes, moving it if need be, and returns it, or null if it
        cannot. The default calls \c std::realloc().
    */
    virtual void *reallocate(void *ptr, size_t size);
};

} // namespace PlatformInterface
} // namespace Qul

// The heap of Nt Quick Ultralite: the engine allocates through these, which use the C heap.
void *qul_malloc(size_t size);
void qul_free(void *ptr);
void *qul_realloc(void *ptr, size_t size);
