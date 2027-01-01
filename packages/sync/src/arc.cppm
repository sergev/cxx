// An object on the heap with several owners in several threads.
export module sync:arc;

import core;
import alloc;
import :atomic;

// The object and the numbers of its owners. The memory is released after the last Weak.
template <class T>
struct Shared {
    sync::Atomic<core::usize> strong{1};
    sync::Atomic<core::usize> weak{1};  // all the Arc together count as one
    union {
        T object;
    };

    Shared() {}
    ~Shared() {}

    void release_weak() {
        // Everything that other owners did must be finished before the last one goes on.
        if (weak.subtract(1, sync::Order::acquire_release) == 1)
            alloc::release(this, sizeof(Shared), alignof(Shared));
    }
};

export namespace sync {

template <class T> class Weak;

// Shares the ownership of an object like alloc::Rc, but the owners may be in different threads.
// Only the numbers of owners are safe: if threads change the object, put a Mutex into the Arc.
template <class T>
class [[nodiscard]] Arc {
public:
    // Constructs the object from `args`. Panics if there is no memory.
    template <class... Args>
    static Arc make(Args&&... args) {
        auto* shared = ::new (alloc::allocate(sizeof(Shared<T>), alignof(Shared<T>))) Shared<T>();
        ::new (static_cast<void*>(__builtin_addressof(shared->object)))
            T(core::forward<Args>(args)...);
        return Arc(shared);
    }

    Arc(const Arc& other) : shared_(other.shared_) {
        if (shared_)
            shared_->strong.add(1, Order::relaxed);
    }
    Arc(Arc&& other) : shared_(core::exchange(other.shared_, nullptr)) {}
    Arc& operator=(Arc other) {
        core::swap(shared_, other.shared_);
        return *this;
    }
    ~Arc() {
        if (shared_ && shared_->strong.subtract(1, Order::acquire_release) == 1) {
            shared_->object.~T();
            shared_->release_weak();
        }
    }

    // Panic if the Arc is empty because it was moved from.
    T& operator*() const { return checked()->object; }
    T* operator->() const { return __builtin_addressof(checked()->object); }

    bool is_empty() const { return shared_ == nullptr; }
    // Other threads may change it at any time.
    core::usize owner_count() const { return shared_ ? shared_->strong.load() : 0; }

    Weak<T> weak() const {
        checked()->weak.add(1, Order::relaxed);
        return Weak<T>(shared_);
    }

    // Whether both share one object.
    friend bool is_same(const Arc& a, const Arc& b) { return a.shared_ == b.shared_; }

private:
    friend class Weak<T>;
    explicit Arc(Shared<T>* shared) : shared_(shared) {}

    Shared<T>* checked() const {
        core::check(shared_ != nullptr, "the Arc is empty");
        return shared_;
    }

    Shared<T>* shared_;
};

// Refers to the object of an Arc without keeping it alive.
template <class T>
class [[nodiscard]] Weak {
public:
    Weak() = default;  // refers to nothing
    Weak(const Weak& other) : shared_(other.shared_) {
        if (shared_)
            shared_->weak.add(1, Order::relaxed);
    }
    Weak(Weak&& other) : shared_(core::exchange(other.shared_, nullptr)) {}
    Weak& operator=(Weak other) {
        core::swap(shared_, other.shared_);
        return *this;
    }
    ~Weak() {
        if (shared_)
            shared_->release_weak();
    }

    // Becomes an owner, if the object still exists.
    core::Option<Arc<T>> upgrade() const {
        if (!shared_)
            return core::none;
        core::usize owners = shared_->strong.load(Order::relaxed);
        do {
            if (owners == 0)
                return core::none;
        } while (!shared_->strong.compare_exchange(owners, owners + 1, Order::acquire));
        return Arc<T>(shared_);
    }

private:
    friend class Arc<T>;
    explicit Weak(Shared<T>* shared) : shared_(shared) {}

    Shared<T>* shared_ = nullptr;
};

}  // namespace sync
