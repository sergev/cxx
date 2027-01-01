import core;
import alloc;
import test;

using alloc::Rc, alloc::Weak;

namespace {

struct Node {
    static inline int alive = 0;
    int value;
    core::Option<Rc<Node>> next;
    Weak<Node> previous;
    explicit Node(int v) : value(v) { alive++; }
    ~Node() { alive--; }
};

}  // namespace

static test::Case sharing{"Rc shares its object", [] {
    {
        auto a = Rc<Node>::make(1);
        {
            Rc<Node> b = a;
            b->value = 2;
            test::equal(a->value, 2);
            test::equal(a.owner_count(), 2u);
            test::check(is_same(a, b));
        }
        test::equal(a.owner_count(), 1u);
        Rc<Node> c = core::move(a);
        test::check(a.is_empty());
        test::panics([&] { (void)a->value; }, "the Rc is empty");
        a = c;
        c = c;
        test::equal(c.owner_count(), 2u);
        c = Rc<Node>::make(3);
        test::equal(Node::alive, 2);
    }
    test::equal(Node::alive, 0);
}};

static test::Case weak{"Weak does not keep the object", [] {
    Weak<Node> observer;
    test::check(!observer.upgrade());
    {
        auto first = Rc<Node>::make(1), second = Rc<Node>::make(2);
        first->next = second;
        second->previous = first.weak();
        observer = second->previous;
        test::equal((*second->previous.upgrade())->value, 1);
        test::equal(first.owner_count(), 1u);
    }
    test::equal(Node::alive, 0);
    test::check(!observer.upgrade());
}};
