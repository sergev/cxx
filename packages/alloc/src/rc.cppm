// An object on the heap with several owners.
export module alloc:rc;

import core;
import :heap;

// The object and the numbers of its owners. The memory is released after the last Weak.
template <class T>
struct Shared {
    core::usize strong = 1;
    core::usize weak = 1;  // all the Rc together count as one
    union {
        T object;
    };

    Shared() {}
    ~Shared() {}

    void release_weak() {
        if (--weak == 0)
            alloc::release(this, sizeof(Shared), alignof(Shared));
    }
};

export namespace alloc {

template <class T> class Weak;

// Shares the ownership of an object. Copying an Rc adds an owner and does not copy the object,
// which is destroyed with its last owner. Only for use within one thread.
//
// Objects that own each other are never destroyed; use Weak for one of the directions.
template <class T>
class [[nodiscard]] Rc {
public:
    // Constructs the object from `args`. Panics if there is no memory.
    template <class... Args>
    static Rc make(Args&&... args) {
        auto* shared = ::new (allocate(sizeof(Shared<T>), alignof(Shared<T>))) Shared<T>();
        ::new (static_cast<void*>(__builtin_addressof(shared->object)))
            T(core::forward<Args>(args)...);
        return Rc(shared);
    }

    Rc(const Rc& other) : shared_(other.shared_) {
        if (shared_)
            shared_->strong++;
    }
    Rc(Rc&& other) : shared_(core::exchange(other.shared_, nullptr)) {}
    Rc& operator=(Rc other) {
        core::swap(shared_, other.shared_);
        return *this;
    }
    ~Rc() {
        if (shared_ && --shared_->strong == 0) {
            shared_->object.~T();
            shared_->release_weak();
        }
    }

    // Panic if the Rc is empty because it was moved from.
    T& operator*() const { return checked()->object; }
    T* operator->() const { return __builtin_addressof(checked()->object); }

    bool is_empty() const { return shared_ == nullptr; }
    core::usize owner_count() const { return shared_ ? shared_->strong : 0; }

    Weak<T> weak() const {
        checked()->weak++;
        return Weak<T>(shared_);
    }

    // Whether both share one object.
    friend bool is_same(const Rc& a, const Rc& b) { return a.shared_ == b.shared_; }

private:
    friend class Weak<T>;
    explicit Rc(Shared<T>* shared) : shared_(shared) {}

    Shared<T>* checked() const {
        core::check(shared_ != nullptr, "the Rc is empty");
        return shared_;
    }

    Shared<T>* shared_;
};

// Refers to the object of an Rc without keeping it alive.
template <class T>
class [[nodiscard]] Weak {
public:
    Weak() = default;  // refers to nothing
    Weak(const Weak& other) : shared_(other.shared_) {
        if (shared_)
            shared_->weak++;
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
    core::Option<Rc<T>> upgrade() const {
        if (!shared_ || shared_->strong == 0)
            return core::none;
        shared_->strong++;
        return Rc<T>(shared_);
    }

private:
    friend class Rc<T>;
    explicit Weak(Shared<T>* shared) : shared_(shared) {}

    Shared<T>* shared_ = nullptr;
};

}  // namespace alloc
