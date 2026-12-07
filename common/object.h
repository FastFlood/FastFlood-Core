#ifndef OBJECT_H
#define OBJECT_H


#include <atomic>
#include <cstddef>
#include <type_traits>
#include "defines.h"
#include "fferror.h"
/**
 * \class Object object.h object.h
 *
 * \brief Reference counted object base class.
 */
class Object {
public:
    /// Default constructor
    Object() =default;

    /// Copy constructor
    Object(const Object &) : m_RefCount(0) {}

    /// Return the current reference count
    size_t getRefCount() const { return m_RefCount; }

    /// Increase the object's reference count by one
    void incRef() const { ++m_RefCount;  }

    /** \brief Decrease the reference count of
     * the object and possibly deallocate it.
     *
     * The object will automatically be deallocated once
     * the reference count reaches zero.
     */
    void decRef(bool dealloc = true) const noexcept;

public:

    // Dispatch a background task with a completion callback.
    // The backgroundTask lambda is executed in the worker thread.
    // After the backgroundTask finishes, the completionTask lambda is executed.
    // If runCompletionOnMainThread is true, completionTask is enqueued for the main thread,
    // otherwise it is executed immediately on the worker thread.
    void DispatchEventToApp(std::function<void(void)> backgroundTask,std::function<void(void)> completionTask, bool runCompletionOnMainThread = true);

protected:
    /** \brief Virtual protected deconstructor.
     * (Will only be called by \ref ref)
     */
    virtual ~Object();
private:
    mutable std::atomic<size_t> m_RefCount { 0 };
};

/**
 * \class ref object.h object.h
 *
 * \brief Reference counting helper.
 *
 * The \a ref template is a simple wrapper to store a pointer to an object. It
 * takes care of increasing and decreasing the object's reference count as
 * needed. When the last reference goes out of scope, the associated object
 * will be deallocated.
 *
 * The advantage over C++ solutions such as ``std::shared_ptr`` is that
 * the reference count is very compactly integrated into the base object
 * itself.
 */
template <typename T> class Ref {
public:
    /// Create a ``nullptr``-valued reference
    Ref() { }

    /// Construct a reference from a pointer
    Ref(T *ptr) : m_ptr(ptr) {
        if (m_ptr)
            ((Object *) m_ptr)->incRef();
    }

    /// Copy constructor
    Ref(const Ref &r) : m_ptr(r.m_ptr) {
        if (m_ptr)
            ((Object *) m_ptr)->incRef();
    }

    /// Move constructor
    Ref(Ref &&r) noexcept : m_ptr(r.m_ptr) {
        r.m_ptr = nullptr;
    }

    /// Destroy this reference
    ~Ref() {
        if (m_ptr)
            ((Object *) m_ptr)->decRef();
    }

    /// Move another reference into the current one
    Ref& operator=(Ref&& r) noexcept {
        if (&r != this) {
            if (m_ptr)
                ((Object *) m_ptr)->decRef();
            m_ptr = r.m_ptr;
            r.m_ptr = nullptr;
        }
        return *this;
    }

    /// Overwrite this reference with another reference
    Ref& operator=(const Ref& r) noexcept {
        if (m_ptr != r.m_ptr) {
            if (r.m_ptr)
                ((Object *) r.m_ptr)->incRef();
            if (m_ptr)
                ((Object *) m_ptr)->decRef();
            m_ptr = r.m_ptr;
        }
        return *this;
    }

    /// Overwrite this reference with a pointer to another object
    Ref& operator=(T *ptr) noexcept {
        if (m_ptr != ptr) {
            if (ptr)
                ((Object *) ptr)->incRef();
            if (m_ptr)
                ((Object *) m_ptr)->decRef();
            m_ptr = ptr;
        }
        return *this;
    }

    // Comparisons (C++20: != and the reversed order, pointer == reference, follow from these). They take a pointer of
    // any type that converts to T* (Window * with a Ref<Widget>): with only const T* there were several equally good
    // ways (through Ref(T*), through operator T*), which Clang reports as ambiguous in C++20.
    friend bool operator==(const Ref & a, const Ref & b) { return a.m_ptr == b.m_ptr; }

    template <typename U> requires std::is_convertible_v<U *, const T *>
    friend bool operator==(const Ref & a, U * b) { return a.m_ptr == b; }

    friend bool operator==(const Ref & a, std::nullptr_t) { return a.m_ptr == nullptr; }

    /// Access the object referenced by this reference
    T* operator->() { return m_ptr; }

    /// Access the object referenced by this reference
    const T* operator->() const { return m_ptr; }

    /// Return a C++ reference to the referenced object
    T& operator*() { return *m_ptr; }

    /// Return a const C++ reference to the referenced object
    const T& operator*() const { return *m_ptr; }

    /// Return a pointer to the referenced object
    operator T* () { return m_ptr; }

    /// Return a const pointer to the referenced object
    T* Get() { return m_ptr; }

    /// Return a pointer to the referenced object
    const T* Get() const { return m_ptr; }

    /// Check if the object is defined
    operator bool() const { return m_ptr != nullptr; }
private:
    T *m_ptr = nullptr;
};





/*
 * Reference counting through free functions, for registering a type with the scripting engine (asCALL_CDECL_OBJLAST).
 * For a type that derives from Object and another base class (GeoMap and ShapeFile: GeoObject first), a member function
 * pointer of Object registered for the type is called with the address of the whole object instead of its Object part,
 * so it changed memory of the other base class instead of the reference count. These functions cast to Object first.
 */
template <typename T> inline void ObjectAddRef(T * o) { if(o != nullptr) static_cast<const Object *>(o)->incRef(); }
template <typename T> inline void ObjectRelease(T * o) { if(o != nullptr) static_cast<const Object *>(o)->decRef(); }

#endif // OBJECT_H
