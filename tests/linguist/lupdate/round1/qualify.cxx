// Qualified names whose later parts lupdate finds through using directives.
namespace N {
class Dialog : public QObject {
    Q_OBJECT
};
class Q : public QObject {
    Q_OBJECT
};
}
namespace N2 {
using namespace N;
class Q2 : public QObject {
    Q_OBJECT
};
}
namespace P {
class R : public QObject {
    Q_OBJECT
};
}
namespace A {
using namespace P;
namespace B {
class C : public QObject {
    Q_OBJECT
};
}
}
namespace M {
using namespace N;
class K : public QObject {
    Q_OBJECT
};
}
class Early : public QObject {
    Q_OBJECT
};
using namespace N2;
class E : public QObject {
    Q_OBJECT
};

// Through the directives of the class's namespaces, the global one included.
void A::B::C::R::f() { tr("through an enclosing namespace"); }
void E::Q2::f() { tr("through the global namespace"); }
// Followed on to what an imported namespace imports.
void E::Dialog::f() { tr("through an imported namespace"); }
// The global directives were consulted for Dialog already.
void E::Dialog::Q2::f() { tr("global directives consulted once"); }
// N2's own directive still counts.
void E::Q2::Dialog::f() { tr("a namespace's own directive"); }
// N, where Dialog was found, is not entered again.
void M::Dialog::Q::f() { tr("a namespace entered once"); }
// A directive written after the class was declared does not count for it.
void Early::Q2::f() { tr("a directive after the class"); }
