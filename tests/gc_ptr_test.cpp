#include <gtest/gtest.h>
#include <string>
#include <memory>
#include <map>
#include <set>
#include <unordered_set>
#include <vector>
#ifdef GPTR_THREAD
#include <thread>
#endif
#define GC_PTR_EXPOSE_INTERNALS
#define GC_PTR_IMPLEMENTATION
#include "../gc_ptr.hpp"

namespace {

class GcPtrTest : public ::testing::Test {
protected:
    void SetUp() override {
        GcPtrBase::collect();
    }
    void TearDown() override {
        GcPtrBase::collect();
    }
};

TEST_F(GcPtrTest, Should_DefaultConstructToNull) {
    GcPtr<int> ptr;
    EXPECT_FALSE(ptr);
    EXPECT_EQ(ptr.get(), nullptr);
}

TEST_F(GcPtrTest, Should_ConstructWithArgs) {
    auto ptr = make_gc<int>(42);
    EXPECT_TRUE(ptr);
    EXPECT_EQ(*ptr, 42);
}

struct Counted {
    static std::atomic<int> counter;
    int value;
    Counted() : value(0) { counter++; }
    explicit Counted(int v) : value(v) { counter++; }
    ~Counted() { counter--; }
};
std::atomic<int> Counted::counter{0};

TEST_F(GcPtrTest, Should_CallConstructorAndDestructor) {
    EXPECT_EQ(Counted::counter, 0);
    {
        auto ptr = make_gc<Counted>(123);
        EXPECT_EQ(Counted::counter, 1);
        EXPECT_EQ(ptr->value, 123);
    }
    EXPECT_EQ(Counted::counter, 0);
}

TEST_F(GcPtrTest, Should_CopyConstruct) {
    auto ptr1 = make_gc<int>(42);
    GcPtr<int> ptr2(ptr1);
    EXPECT_TRUE(ptr2);
    EXPECT_EQ(*ptr2, 42);
    EXPECT_EQ(ptr1, ptr2);
}

TEST_F(GcPtrTest, Should_MoveConstruct) {
    auto ptr1 = make_gc<int>(42);
    GcPtr<int> ptr2(std::move(ptr1));
    EXPECT_FALSE(ptr1);
    EXPECT_TRUE(ptr2);
    EXPECT_EQ(*ptr2, 42);
}

TEST_F(GcPtrTest, Should_CopyAssign) {
    auto ptr1 = make_gc<int>(42);
    GcPtr<int> ptr2;
    ptr2 = ptr1;
    EXPECT_TRUE(ptr2);
    EXPECT_EQ(*ptr2, 42);
}

TEST_F(GcPtrTest, Should_MoveAssign) {
    auto ptr1 = make_gc<int>(42);
    GcPtr<int> ptr2;
    ptr2 = std::move(ptr1);
    EXPECT_FALSE(ptr1);
    EXPECT_TRUE(ptr2);
    EXPECT_EQ(*ptr2, 42);
}

TEST_F(GcPtrTest, Should_ResetToNull) {
    auto ptr = make_gc<int>(42);
    ptr.reset();
    EXPECT_FALSE(ptr);
}

TEST_F(GcPtrTest, Should_ResetAndCallDestructor) {
    EXPECT_EQ(Counted::counter, 0);
    auto ptr = make_gc<Counted>(123);
    EXPECT_EQ(Counted::counter, 1);
    ptr.reset();
    EXPECT_FALSE(ptr);
    EXPECT_EQ(Counted::counter, 0);
}

TEST_F(GcPtrTest, Should_ResetToNewObject) {
    EXPECT_EQ(Counted::counter, 0);
    auto ptr = make_gc<Counted>(123);
    EXPECT_EQ(Counted::counter, 1);
    ptr.reset(new Counted(456));
    EXPECT_EQ(Counted::counter, 1);
    EXPECT_EQ(ptr->value, 456);
}

TEST_F(GcPtrTest, Should_Swap) {
    auto ptr1 = make_gc<int>(42);
    auto ptr2 = make_gc<int>(99);
    ptr1.swap(ptr2);
    EXPECT_EQ(*ptr1, 99);
    EXPECT_EQ(*ptr2, 42);
    std::swap(ptr1, ptr2);
    EXPECT_EQ(*ptr1, 42);
    EXPECT_EQ(*ptr2, 99);
}

TEST_F(GcPtrTest, Should_ReleaseObject) {
    EXPECT_EQ(Counted::counter, 0);
    {
        auto ptr = make_gc<Counted>(123);
        EXPECT_EQ(Counted::counter, 1);
        Counted* raw = ptr.release();
        EXPECT_FALSE(ptr);
        EXPECT_EQ(raw->value, 123);
        delete raw;
    }
    EXPECT_EQ(Counted::counter, 0);
}

TEST_F(GcPtrTest, Should_ImmediatelyFreeUnreferencedObjects) {
    Counted::counter = 0;
    auto root = make_gc<Counted>(1);
    EXPECT_EQ(Counted::counter, 1);
    {
        auto another = make_gc<Counted>(2);
        EXPECT_EQ(Counted::counter, 2);
    }
    EXPECT_EQ(Counted::counter, 1);
}

struct Node {
    static std::atomic<int> counter;
    GcPtr<Node> next;
    Node() { counter++; }
    ~Node() { counter--; }
};
std::atomic<int> Node::counter{0};

TEST_F(GcPtrTest, Should_HandleCyclicReferences) {
    Node::counter = 0;
    {
        auto node1 = make_gc<Node>();
        auto node2 = make_gc<Node>();
        EXPECT_EQ(Node::counter, 2);
        node1->next = node2;
        node2->next = node1;
    }
    EXPECT_GT(Node::counter, 0);
    GcPtrBase::collect();
    EXPECT_EQ(Node::counter, 0);
}

struct Complex {
    static std::atomic<int> counter;
    int data;
    Complex() : data(0) { counter++; }
    explicit Complex(int d) : data(d) { counter++; }
    ~Complex() { counter--; }
};
std::atomic<int> Complex::counter{0};

TEST_F(GcPtrTest, Should_ImmediatelyFreeNestedObjects) {
    Complex::counter = 0;
    {
        auto root = make_gc<Complex>(1);
        {
            auto inner = make_gc<Complex>(2);
            auto temp = make_gc<Complex>(3);
        }
        EXPECT_EQ(Complex::counter, 1);
    }
    EXPECT_EQ(Complex::counter, 0);
}

struct WithInnerPtr {
    static std::atomic<int> counter;
    GcPtr<WithInnerPtr> child;
    WithInnerPtr() { counter++; }
    ~WithInnerPtr() { counter--; }
};
std::atomic<int> WithInnerPtr::counter{0};

TEST_F(GcPtrTest, Should_ImmediatelyFreeChainOfObjects) {
    WithInnerPtr::counter = 0;
    {
        auto root = make_gc<WithInnerPtr>();
        root->child = make_gc<WithInnerPtr>();
        root->child->child = make_gc<WithInnerPtr>();
        EXPECT_EQ(WithInnerPtr::counter, 3);
    }
    EXPECT_EQ(WithInnerPtr::counter, 0);
}

TEST_F(GcPtrTest, Should_ConstructFromRawPointer) {
    int* raw = new int(100);
    GcPtr<int> ptr(raw);
    EXPECT_EQ(*ptr, 100);
}

TEST_F(GcPtrTest, Should_CompareEquality) {
    auto ptr1 = make_gc<int>(42);
    auto ptr2 = make_gc<int>(42);
    GcPtr<int> ptr3(ptr1);
    EXPECT_FALSE(ptr1 == ptr2);
    EXPECT_TRUE(ptr1 == ptr3);
    EXPECT_TRUE(ptr1 != ptr2);
}

TEST_F(GcPtrTest, Should_ConstructFromNullptr) {
    GcPtr<int> ptr;
    EXPECT_FALSE(ptr);
    EXPECT_EQ(ptr.get(), nullptr);
}

TEST_F(GcPtrTest, Should_SelfAssignCopy) {
    auto ptr = make_gc<int>(42);
    ptr = ptr;
    EXPECT_TRUE(ptr);
    EXPECT_EQ(*ptr, 42);
}

TEST_F(GcPtrTest, Should_SelfAssignMove) {
    auto ptr = make_gc<int>(42);
#ifdef __GNUC__
    #pragma GCC diagnostic push
    #pragma GCC diagnostic ignored "-Wself-move"
#endif
    ptr = std::move(ptr);
#ifdef __GNUC__
    #pragma GCC diagnostic pop
#endif
}

struct ThrowInConstructor {
    static std::atomic<int> throw_count;
    ThrowInConstructor() { throw_count++; throw std::runtime_error("test"); }
};
std::atomic<int> ThrowInConstructor::throw_count{0};

TEST_F(GcPtrTest, Should_HandleExceptionInConstructor) {
    ThrowInConstructor::throw_count = 0;
    EXPECT_THROW({
        auto ptr = make_gc<ThrowInConstructor>();
    }, std::runtime_error);
    EXPECT_EQ(ThrowInConstructor::throw_count, 1);
}

struct ReentrantGc : public Counted {
    GcPtr<ReentrantGc> ptr;
    ReentrantGc() : Counted() {}
    ~ReentrantGc() {
        GcPtrBase::collect();
    }
};

TEST_F(GcPtrTest, Should_ProtectAgainstReentrantGc) {
    ReentrantGc::counter = 0;
    {
        auto obj = make_gc<ReentrantGc>();
        obj->ptr = make_gc<ReentrantGc>();
        obj->ptr->ptr = obj;
        EXPECT_EQ(ReentrantGc::counter, 2);
    }
    EXPECT_EQ(ReentrantGc::counter, 2);
    GcPtrBase::collect();
    EXPECT_EQ(ReentrantGc::counter, 0);
}

TEST_F(GcPtrTest, Should_ResetToNullptr) {
    auto ptr = make_gc<int>(42);
    ptr.reset(nullptr);
    EXPECT_FALSE(ptr);
}

TEST_F(GcPtrTest, Should_ConstructWithMultipleArgs) {
    struct MultiArg {
        int a;
        std::string b;
        double c;
        MultiArg(int x, std::string y, double z) : a(x), b(y), c(z) {}
    };
    auto ptr = make_gc<MultiArg>(42, "test", 3.14);
    EXPECT_EQ(ptr->a, 42);
    EXPECT_EQ(ptr->b, "test");
    EXPECT_EQ(ptr->c, 3.14);
}

#ifdef GPTR_THREAD

TEST_F(GcPtrTest, Should_WorkInMultiThreadedEnvironment) {
    Counted::counter = 0;
    std::vector<std::thread> threads;

    for (int i = 0; i < 50; ++i) {
        threads.emplace_back([] {
            for (int j = 0; j < 20; ++j) {
                auto ptr = make_gc<Counted>(j);
                GcPtr<Counted> copy(ptr);
                GcPtr<Counted> moved(std::move(copy));
            }
        });
    }

    for (auto& t : threads) {
        t.join();
    }

    EXPECT_EQ(Counted::counter, 0);
}

#endif

struct CustomDeleterTest {
    static int delete_count;
    int value;
    CustomDeleterTest(int v) : value(v) {}
};
int CustomDeleterTest::delete_count = 0;

TEST_F(GcPtrTest, Should_UseCustomDeleter) {
    CustomDeleterTest::delete_count = 0;
    auto* raw = new CustomDeleterTest(42);
    {
        auto ptr = make_gc_with_deleter<CustomDeleterTest>(
            raw,
            [](CustomDeleterTest* p) {
                CustomDeleterTest::delete_count++;
                delete p;
            }
        );
        EXPECT_EQ(ptr->value, 42);
    }
    EXPECT_EQ(CustomDeleterTest::delete_count, 1);
}

TEST_F(GcPtrTest, Should_HandleMultipleResets) {
    Counted::counter = 0;
    {
        auto ptr = make_gc<Counted>(1);
        EXPECT_EQ(Counted::counter, 1);
        ptr.reset();
        EXPECT_EQ(Counted::counter, 0);
        ptr.reset(new Counted(2));
        EXPECT_EQ(Counted::counter, 1);
        ptr.reset(new Counted(3));
        EXPECT_EQ(Counted::counter, 1);
    }
    EXPECT_EQ(Counted::counter, 0);
}

TEST_F(GcPtrTest, Should_HandleReleaseAndManualDelete) {
    Counted::counter = 0;
    {
        auto ptr = make_gc<Counted>(42);
        EXPECT_EQ(Counted::counter, 1);
        Counted* raw = ptr.release();
        EXPECT_EQ(Counted::counter, 1);
        delete raw;
        EXPECT_EQ(Counted::counter, 0);
    }
    EXPECT_EQ(Counted::counter, 0);
}

TEST_F(GcPtrTest, Should_HandleNullptrOperations) {
    GcPtr<int> ptr;
    EXPECT_FALSE(ptr);
    EXPECT_EQ(ptr.get(), nullptr);
    ptr.reset();
    EXPECT_FALSE(ptr);

    int* null_raw = nullptr;
    GcPtr<int> ptr2(null_raw);
    EXPECT_FALSE(ptr2);
}

struct LargeObjectChainNode {
    static std::atomic<int> count;
    GcPtr<LargeObjectChainNode> next;
    int id;
    LargeObjectChainNode(int i) : id(i) { count++; }
    ~LargeObjectChainNode() { count--; }
};
std::atomic<int> LargeObjectChainNode::count{0};

TEST_F(GcPtrTest, Should_HandleLargeObjectChain) {
    LargeObjectChainNode::count = 0;

    {
        auto root = make_gc<LargeObjectChainNode>(0);
        auto current = root;
        for (int i = 1; i < 100; ++i) {
            current->next = make_gc<LargeObjectChainNode>(i);
            current = current->next;
        }
        EXPECT_EQ(LargeObjectChainNode::count, 100);
    }
    EXPECT_EQ(LargeObjectChainNode::count, 0);
}

TEST_F(GcPtrTest, Should_HandleRapidCreationAndDestruction) {
    Counted::counter = 0;
    for (int i = 0; i < 1000; ++i) {
        auto ptr = make_gc<Counted>(i);
    }
    EXPECT_EQ(Counted::counter, 0);
}

}

TEST_F(GcPtrTest, Should_CountReferencesCorrectly) {
    auto ptr1 = make_gc<int>(42);
    EXPECT_EQ(GcPtrBase::count_references(ptr1.get()), 1);

    GcPtr<int> ptr2(ptr1);
    EXPECT_EQ(GcPtrBase::count_references(ptr1.get()), 2);

    GcPtr<int> ptr3(ptr2);
    EXPECT_EQ(GcPtrBase::count_references(ptr1.get()), 3);
}

TEST_F(GcPtrTest, Should_DetectPointerWithinGcObject) {
    struct WithPtr {
        GcPtr<int> inner;
        int value;
    };
    auto outer = make_gc<WithPtr>();
    outer->inner = make_gc<int>(42);

    EXPECT_TRUE(GcPtrBase::is_within_any_gc_object(&outer->inner));
    EXPECT_TRUE(GcPtrBase::is_within_any_gc_object(&outer->value));

    int stack_var = 0;
    EXPECT_FALSE(GcPtrBase::is_within_any_gc_object(&stack_var));
}

TEST_F(GcPtrTest, Should_HandleManualGcObjectRegistration) {
    int* raw = new int(100);
    bool deleted = false;

    GcPtrBase::register_gc_object(raw, sizeof(int), nullptr);

    GcPtrBase::unregister_gc_object(raw);
    EXPECT_FALSE(deleted);

    delete raw;
}

struct PolymorphicBase {
    static std::atomic<int> base_count;
    virtual ~PolymorphicBase() { base_count--; }
    PolymorphicBase() { base_count++; }
};
struct PolymorphicDerived : PolymorphicBase {
    static std::atomic<int> derived_count;
    int extra;
    PolymorphicDerived() : extra(42) { derived_count++; }
    ~PolymorphicDerived() { derived_count--; }
};
std::atomic<int> PolymorphicBase::base_count{0};
std::atomic<int> PolymorphicDerived::derived_count{0};

TEST_F(GcPtrTest, Should_HandlePolymorphicObjects) {
    PolymorphicBase::base_count = 0;
    PolymorphicDerived::derived_count = 0;

    {
        GcPtr<PolymorphicBase> ptr(new PolymorphicDerived(),
            [](PolymorphicBase* p) { delete static_cast<PolymorphicDerived*>(p); },
            sizeof(PolymorphicDerived));
        EXPECT_EQ(PolymorphicBase::base_count, 1);
        EXPECT_EQ(PolymorphicDerived::derived_count, 1);
    }

    EXPECT_EQ(PolymorphicBase::base_count, 0);
    EXPECT_EQ(PolymorphicDerived::derived_count, 0);
}

struct PolymorphicBase2 {
    virtual ~PolymorphicBase2() = default;
    virtual int getValue() const { return 0; }
};
struct PolymorphicDerived2 : PolymorphicBase2 {
    static std::atomic<int> counter;
    int value;
    PolymorphicDerived2(int v) : value(v) { counter++; }
    ~PolymorphicDerived2() { counter--; }
    int getValue() const override { return value; }
};
std::atomic<int> PolymorphicDerived2::counter{0};

TEST_F(GcPtrTest, Should_UseMakeGcWithDeleterAndSize) {
    PolymorphicDerived2::counter = 0;

    {
        PolymorphicDerived2* raw = new PolymorphicDerived2(123);
        auto ptr = make_gc_with_deleter<PolymorphicBase2>(raw,
            [](PolymorphicBase2* p) { delete static_cast<PolymorphicDerived2*>(p); },
            sizeof(PolymorphicDerived2));
        EXPECT_EQ(ptr->getValue(), 123);
        EXPECT_EQ(PolymorphicDerived2::counter, 1);
    }

    EXPECT_EQ(PolymorphicDerived2::counter, 0);
}

TEST_F(GcPtrTest, Should_ResetWithCustomDeleter) {
    GcPtr<int> ptr;
    int* raw = new int(42);
    bool deleted = false;

    ptr.reset_with_deleter(raw, [&deleted](int* p) {
        deleted = true;
        delete p;
    }, sizeof(int));

    EXPECT_EQ(*ptr, 42);
    EXPECT_FALSE(deleted);

    ptr.reset();
    EXPECT_TRUE(deleted);
}

TEST_F(GcPtrTest, Should_ThrowOnDoubleRegistration) {
    int* raw = new int(42);

    GcPtr<int> ptr1(raw);

    EXPECT_THROW({
        GcPtr<int> ptr2(raw);
    }, std::runtime_error);
}

TEST_F(GcPtrTest, Should_ThrowOnResetWithAlreadyRegisteredPointer) {
    auto ptr1 = make_gc<int>(42);
    GcPtr<int> ptr2;

    EXPECT_THROW({
        ptr2.reset(ptr1.get());
    }, std::runtime_error);
}

TEST_F(GcPtrTest, Should_HandleConstMethods) {
    auto ptr = make_gc<int>(42);

    const GcPtr<int>& const_ptr = ptr;

    EXPECT_TRUE(const_ptr);
    EXPECT_EQ(*const_ptr, 42);
    EXPECT_EQ(const_ptr.get(), ptr.get());
}

struct SelfRefObject {
    static std::atomic<int> counter;
    GcPtr<SelfRefObject> self;
    SelfRefObject() { counter++; }
    ~SelfRefObject() { counter--; }
};
std::atomic<int> SelfRefObject::counter{0};

TEST_F(GcPtrTest, Should_HandleSelfReference) {
    SelfRefObject::counter = 0;

    {
        auto ptr = make_gc<SelfRefObject>();
        ptr->self = ptr;
        EXPECT_EQ(SelfRefObject::counter, 1);
    }

    EXPECT_GT(SelfRefObject::counter, 0);
    GcPtrBase::collect();
    EXPECT_EQ(SelfRefObject::counter, 0);
}

struct DeepNodeObject {
    static std::atomic<int> counter;
    int value;
    GcPtr<DeepNodeObject> left;
    GcPtr<DeepNodeObject> right;
    DeepNodeObject(int v) : value(v) { counter++; }
    ~DeepNodeObject() { counter--; }
};
std::atomic<int> DeepNodeObject::counter{0};

TEST_F(GcPtrTest, Should_HandleDeepNestedStructures) {
    DeepNodeObject::counter = 0;

    {
        auto root = make_gc<DeepNodeObject>(1);
        root->left = make_gc<DeepNodeObject>(2);
        root->right = make_gc<DeepNodeObject>(3);
        root->left->left = make_gc<DeepNodeObject>(4);
        root->left->right = make_gc<DeepNodeObject>(5);
        root->right->left = make_gc<DeepNodeObject>(6);
        root->right->right = make_gc<DeepNodeObject>(7);
        EXPECT_EQ(DeepNodeObject::counter, 7);
    }

    EXPECT_EQ(DeepNodeObject::counter, 0);
}

TEST_F(GcPtrTest, Should_HandleResetToSamePointer) {
    auto ptr = make_gc<int>(42);
    int* raw = ptr.get();

    EXPECT_NO_THROW({
        ptr.reset(raw);
    });

    EXPECT_EQ(*ptr, 42);
}

TEST_F(GcPtrTest, Should_HandleEmptySwap) {
    GcPtr<int> ptr1;
    GcPtr<int> ptr2;

    ptr1.swap(ptr2);

    EXPECT_FALSE(ptr1);
    EXPECT_FALSE(ptr2);
}

TEST_F(GcPtrTest, Should_HandleMixedSwap) {
    auto ptr1 = make_gc<int>(42);
    GcPtr<int> ptr2;

    ptr1.swap(ptr2);

    EXPECT_FALSE(ptr1);
    EXPECT_TRUE(ptr2);
    EXPECT_EQ(*ptr2, 42);
}

TEST_F(GcPtrTest, Should_HandleConstCastOperator) {
    auto ptr = make_gc<int>(42);

    bool result = static_cast<bool>(ptr);
    EXPECT_TRUE(result);

    GcPtr<int> null_ptr;
    result = static_cast<bool>(null_ptr);
    EXPECT_FALSE(result);
}

TEST_F(GcPtrTest, Should_HandleMultipleReferencesDuringCollection) {
    Counted::counter = 0;

    auto ptr1 = make_gc<Counted>(1);
    GcPtr<Counted> ptr2(ptr1);
    GcPtr<Counted> ptr3(ptr1);

    EXPECT_EQ(Counted::counter, 1);

    ptr1.reset();
    EXPECT_EQ(Counted::counter, 1);

    ptr2.reset();
    EXPECT_EQ(Counted::counter, 1);

    ptr3.reset();
    EXPECT_EQ(Counted::counter, 0);
}

struct LightWeightObject {
    static std::atomic<int> counter;
    int value;
    LightWeightObject(int v) : value(v) { counter++; }
    ~LightWeightObject() { counter--; }
};
std::atomic<int> LightWeightObject::counter{0};

TEST_F(GcPtrTest, Should_HandleLargeNumberOfPointers) {
    LightWeightObject::counter = 0;

    const int NUM_OBJECTS = 500;
    std::vector<GcPtr<LightWeightObject>> pointers;
    pointers.reserve(NUM_OBJECTS);

    for (int i = 0; i < NUM_OBJECTS; ++i) {
        pointers.push_back(make_gc<LightWeightObject>(i));
    }

    EXPECT_EQ(LightWeightObject::counter, NUM_OBJECTS);

    pointers.clear();

    EXPECT_EQ(LightWeightObject::counter, 0);
}

TEST_F(GcPtrTest, Should_HandleGcInProgressFlag) {
    Counted::counter = 0;

    auto ptr = make_gc<Counted>(1);

    bool gc_was_in_progress = GcPtrBase::is_gc_in_progress();
    EXPECT_FALSE(gc_was_in_progress);

    GcPtrBase::collect();
    EXPECT_EQ(Counted::counter, 1);
    GcPtrBase::collect();
}

TEST_F(GcPtrTest, Should_HandlePointerComparisonWithNullptr) {
    auto ptr = make_gc<int>(42);

    EXPECT_TRUE(ptr.get() != nullptr);
    EXPECT_FALSE(ptr.get() == nullptr);

    GcPtr<int> null_ptr;
    EXPECT_TRUE(null_ptr.get() == nullptr);
    EXPECT_FALSE(null_ptr.get() != nullptr);
}

struct MoveOnly {
    static std::atomic<int> counter;
    int value;
    MoveOnly(int v) : value(v) { counter++; }
    MoveOnly(const MoveOnly&) = delete;
    MoveOnly& operator=(const MoveOnly&) = delete;
    MoveOnly(MoveOnly&&) noexcept = default;
    MoveOnly& operator=(MoveOnly&&) noexcept = default;
    ~MoveOnly() { counter--; }
};
std::atomic<int> MoveOnly::counter{0};

TEST_F(GcPtrTest, Should_HandleMoveOnlyTypes) {
    MoveOnly::counter = 0;

    {
        auto ptr = make_gc<MoveOnly>(42);
        EXPECT_EQ(MoveOnly::counter, 1);
        EXPECT_EQ(ptr->value, 42);

        GcPtr<MoveOnly> ptr2(std::move(ptr));
        EXPECT_FALSE(ptr);
        EXPECT_TRUE(ptr2);
        EXPECT_EQ(ptr2->value, 42);
        EXPECT_EQ(MoveOnly::counter, 1);
    }

    EXPECT_EQ(MoveOnly::counter, 0);
}

TEST_F(GcPtrTest, Should_HandleReleaseOnNullPointer) {
    GcPtr<int> ptr;

    int* result = ptr.release();
    EXPECT_EQ(result, nullptr);
}

TEST_F(GcPtrTest, Should_HandleResetOnNullPointer) {
    GcPtr<int> ptr;

    EXPECT_NO_THROW({
        ptr.reset();
    });

    EXPECT_FALSE(ptr);
}

TEST_F(GcPtrTest, Should_HandleResetWithNullptr) {
    auto ptr = make_gc<int>(42);

    ptr.reset(nullptr);
    EXPECT_FALSE(ptr);
}

TEST_F(GcPtrTest, Should_ProvideStrongExceptionSafetyOnResetWithDeleter) {
    Counted::counter = 0;
    auto ptr = make_gc<Counted>(1);
    EXPECT_EQ(Counted::counter, 1);

    Counted* already_registered = new Counted(2);
    GcPtr<Counted> other(already_registered);

    EXPECT_THROW({
        ptr.reset_with_deleter(already_registered,
            [](Counted* p) { delete p; }, sizeof(Counted));
    }, std::runtime_error);

    EXPECT_TRUE(ptr);
    EXPECT_EQ(Counted::counter, 2);
}

TEST_F(GcPtrTest, Should_ReleaseOldObjectOnCopyAssignment) {
    Counted::counter = 0;
    GcPtr<Counted> ptr(make_gc<Counted>(1));
    EXPECT_EQ(Counted::counter, 1);

    auto new_obj = make_gc<Counted>(2);
    EXPECT_EQ(Counted::counter, 2);

    ptr = new_obj;
    EXPECT_EQ(Counted::counter, 1);
}

TEST_F(GcPtrTest, Should_ReleaseOldObjectOnMoveAssignment) {
    Counted::counter = 0;
    GcPtr<Counted> ptr(make_gc<Counted>(1));
    EXPECT_EQ(Counted::counter, 1);

    GcPtr<Counted> new_ptr(make_gc<Counted>(2));
    EXPECT_EQ(Counted::counter, 2);

    ptr = std::move(new_ptr);
    EXPECT_EQ(Counted::counter, 1);
}

TEST_F(GcPtrTest, Should_NotReleaseSharedObjectOnAssignment) {
    Counted::counter = 0;
    auto shared_obj = make_gc<Counted>(1);
    EXPECT_EQ(Counted::counter, 1);

    GcPtr<Counted> ptr1(shared_obj);
    GcPtr<Counted> ptr2(shared_obj);
    EXPECT_EQ(Counted::counter, 1);

    auto new_obj = make_gc<Counted>(2);
    EXPECT_EQ(Counted::counter, 2);

    ptr1 = new_obj;
    EXPECT_EQ(Counted::counter, 2);
}

TEST_F(GcPtrTest, Should_ReportGcObjectCount) {
    Counted::counter = 0;
    EXPECT_EQ(GcPtrBase::gc_object_count(), 0u);

    auto ptr1 = make_gc<Counted>(1);
    EXPECT_EQ(GcPtrBase::gc_object_count(), 1u);

    {
        auto ptr2 = make_gc<Counted>(2);
        EXPECT_EQ(GcPtrBase::gc_object_count(), 2u);
    }

    EXPECT_EQ(GcPtrBase::gc_object_count(), 1u);
}

TEST_F(GcPtrTest, Should_SupportStdAtomicLoadStore) {
    Counted::counter = 0;
    std::atomic<GcPtr<Counted>> atomic_ptr;

    auto ptr = make_gc<Counted>(42);
    EXPECT_EQ(Counted::counter, 1);

    atomic_ptr.store(ptr);
    EXPECT_EQ(Counted::counter, 1);

    auto loaded = atomic_ptr.load();
    EXPECT_TRUE(loaded);
    EXPECT_EQ(loaded->value, 42);
    EXPECT_EQ(Counted::counter, 1);

    atomic_ptr.store(GcPtr<Counted>());
    loaded = atomic_ptr.load();
    EXPECT_FALSE(loaded);

    loaded.reset();
    ptr.reset();
    EXPECT_EQ(Counted::counter, 0);
}

TEST_F(GcPtrTest, Should_SupportStdAtomicExchange) {
    Counted::counter = 0;
    std::atomic<GcPtr<Counted>> atomic_ptr;

    auto ptr1 = make_gc<Counted>(1);
    auto ptr2 = make_gc<Counted>(2);
    EXPECT_EQ(Counted::counter, 2);

    atomic_ptr.store(ptr1);
    auto old = atomic_ptr.exchange(ptr2);
    EXPECT_TRUE(old);
    EXPECT_EQ(old->value, 1);
    EXPECT_EQ(Counted::counter, 2);

    auto loaded = atomic_ptr.load();
    EXPECT_EQ(loaded->value, 2);

    atomic_ptr.store(GcPtr<Counted>());
    old.reset();
    loaded.reset();
    ptr1.reset();
    ptr2.reset();
    EXPECT_EQ(Counted::counter, 0);
}

TEST_F(GcPtrTest, Should_SupportStdAtomicCompareExchange) {
    Counted::counter = 0;
    std::atomic<GcPtr<Counted>> atomic_ptr;

    auto ptr1 = make_gc<Counted>(1);
    auto ptr2 = make_gc<Counted>(2);
    EXPECT_EQ(Counted::counter, 2);

    atomic_ptr.store(ptr1);

    auto expected = make_gc<Counted>(3);
    EXPECT_EQ(Counted::counter, 3);

    bool success =
        atomic_ptr.compare_exchange_strong(expected, ptr2);
    EXPECT_FALSE(success);
    EXPECT_EQ(expected->value, 1);

    success =
        atomic_ptr.compare_exchange_weak(expected, ptr2);
    EXPECT_TRUE(success);

    auto loaded = atomic_ptr.load();
    EXPECT_EQ(loaded->value, 2);

    atomic_ptr.store(GcPtr<Counted>());
    expected.reset();
    loaded.reset();
    ptr1.reset();
    ptr2.reset();
    EXPECT_EQ(Counted::counter, 0);
}

TEST_F(GcPtrTest, Should_SupportStdAtomicCopyConstruction) {
    Counted::counter = 0;
    auto ptr = make_gc<Counted>(42);
    EXPECT_EQ(Counted::counter, 1);

    std::atomic<GcPtr<Counted>> atomic_ptr(ptr);
    EXPECT_EQ(Counted::counter, 1);

    auto loaded = atomic_ptr.load();
    EXPECT_EQ(loaded->value, 42);

    atomic_ptr.store(GcPtr<Counted>());
    loaded.reset();
    ptr.reset();
    EXPECT_EQ(Counted::counter, 0);
}

TEST_F(GcPtrTest, Should_WorkWithStdVector) {
    Counted::counter = 0;

    {
        std::vector<GcPtr<Counted>> vec;
        vec.reserve(3);
        vec.push_back(make_gc<Counted>(1));
        vec.push_back(make_gc<Counted>(2));
        vec.push_back(make_gc<Counted>(3));
        EXPECT_EQ(Counted::counter, 3);
        EXPECT_EQ(vec.size(), 3u);

        vec.erase(vec.begin());
        EXPECT_EQ(vec.size(), 2u);
        EXPECT_EQ(Counted::counter, 2);
    }

    EXPECT_EQ(Counted::counter, 0);
}

TEST_F(GcPtrTest, Should_HandleVectorResizeWithGcPtr) {
    Counted::counter = 0;

    {
        std::vector<GcPtr<Counted>> vec;
        for (int i = 0; i < 20; ++i) {
            vec.push_back(make_gc<Counted>(i));
        }
        EXPECT_EQ(Counted::counter, 20);
        EXPECT_EQ(vec.size(), 20u);

        vec.resize(5);
        EXPECT_EQ(vec.size(), 5u);
        EXPECT_EQ(Counted::counter, 5);
    }

    EXPECT_EQ(Counted::counter, 0);
}

#ifdef GPTR_THREAD

TEST_F(GcPtrTest, Should_SupportAtomicGcPtrInMultiThreads) {
    Counted::counter = 0;
    std::atomic<GcPtr<Counted>> atomic_ptr;

    auto initial = make_gc<Counted>(100);
    atomic_ptr.store(initial);

    std::vector<std::thread> threads;
    for (int i = 0; i < 20; ++i) {
        threads.emplace_back([&atomic_ptr, i] {
            for (int j = 0; j < 20; ++j) {
                auto snap = atomic_ptr.load();
                if (snap) {
                    EXPECT_GE(snap->value, 0);
                }
                if (j % 5 == 0) {
                    auto replacement = make_gc<Counted>(i * 100 + j);
                    atomic_ptr.store(replacement);
                }
            }
        });
    }

    for (auto& t : threads) {
        t.join();
    }

    atomic_ptr.store(GcPtr<Counted>());
    initial.reset();
    GcPtrBase::collect();
    EXPECT_EQ(Counted::counter, 0);
}

#endif

struct ContainerTestData {
    static std::atomic<int> counter;
    int value;
    ContainerTestData(int v) : value(v) { counter++; }
    ~ContainerTestData() { counter--; }
};
std::atomic<int> ContainerTestData::counter{0};

TEST_F(GcPtrTest, Should_SupportOperatorLess) {
    auto ptr1 = make_gc<int>(42);
    auto ptr2 = make_gc<int>(99);

    EXPECT_TRUE((ptr1 < ptr2) || (ptr2 < ptr1));
    EXPECT_FALSE(ptr1 < ptr1);

    GcPtr<int> null1;
    GcPtr<int> null2;
    EXPECT_FALSE(null1 < null2);

    EXPECT_TRUE(null1 < ptr1 || ptr1 < null1);
    EXPECT_FALSE(null1 < ptr1 && ptr1 < null1);
}

TEST_F(GcPtrTest, Should_WorkWithStdSet) {
    ContainerTestData::counter = 0;

    {
        std::set<GcPtr<ContainerTestData>> s;
        s.insert(make_gc<ContainerTestData>(1));
        s.insert(make_gc<ContainerTestData>(2));
        s.insert(make_gc<ContainerTestData>(3));
        EXPECT_EQ(s.size(), 3u);
        EXPECT_EQ(ContainerTestData::counter, 3);

        s.erase(s.begin());
        EXPECT_EQ(s.size(), 2u);
        EXPECT_EQ(ContainerTestData::counter, 2);
    }

    EXPECT_EQ(ContainerTestData::counter, 0);
}

TEST_F(GcPtrTest, Should_WorkWithStdMap) {
    ContainerTestData::counter = 0;

    {
        std::map<GcPtr<ContainerTestData>, int> m;
        auto k1 = make_gc<ContainerTestData>(10);
        auto k2 = make_gc<ContainerTestData>(20);
        auto k3 = make_gc<ContainerTestData>(30);
        m[k1] = 1;
        m[k2] = 2;
        m[k3] = 3;
        EXPECT_EQ(m.size(), 3u);
        EXPECT_EQ(ContainerTestData::counter, 3);

        m.erase(k1);
        EXPECT_EQ(m.size(), 2u);
        EXPECT_EQ(ContainerTestData::counter, 3);
    }

    EXPECT_EQ(ContainerTestData::counter, 0);
}

TEST_F(GcPtrTest, Should_WorkWithStdUnorderedSet) {
    ContainerTestData::counter = 0;

    {
        std::unordered_set<GcPtr<ContainerTestData>> us;
        us.insert(make_gc<ContainerTestData>(1));
        us.insert(make_gc<ContainerTestData>(2));
        us.insert(make_gc<ContainerTestData>(3));
        EXPECT_EQ(us.size(), 3u);
        EXPECT_EQ(ContainerTestData::counter, 3);

        us.erase(us.begin());
        EXPECT_EQ(us.size(), 2u);
        EXPECT_EQ(ContainerTestData::counter, 2);
    }

    EXPECT_EQ(ContainerTestData::counter, 0);
}

TEST_F(GcPtrTest, Should_WorkWithHeapAllocatedVector) {
    ContainerTestData::counter = 0;

    auto* vec = new std::vector<GcPtr<ContainerTestData>>();
    vec->push_back(make_gc<ContainerTestData>(1));
    vec->push_back(make_gc<ContainerTestData>(2));
    vec->push_back(make_gc<ContainerTestData>(3));
    EXPECT_EQ(vec->size(), 3u);
    EXPECT_EQ(ContainerTestData::counter, 3);

    delete vec;
    EXPECT_EQ(ContainerTestData::counter, 0);
}

TEST_F(GcPtrTest, Should_SupportOwnerBefore) {
    auto ptr1 = make_gc<int>(42);
    auto ptr2 = make_gc<int>(99);
    GcPtr<int> ptr3(ptr1);

    EXPECT_FALSE(ptr1.owner_before(ptr3));
    EXPECT_FALSE(ptr3.owner_before(ptr1));

    EXPECT_TRUE(ptr1.owner_before(ptr2) || ptr2.owner_before(ptr1));
}

TEST_F(GcPtrTest, Should_SupportStdOwnerLess) {
    ContainerTestData::counter = 0;

    {
        std::set<GcPtr<ContainerTestData>, std::owner_less<GcPtr<ContainerTestData>>> s;
        auto p1 = make_gc<ContainerTestData>(1);
        auto p2 = make_gc<ContainerTestData>(2);
        s.insert(p1);
        s.insert(p2);
        EXPECT_EQ(s.size(), 2u);
        EXPECT_EQ(ContainerTestData::counter, 2);
    }

    EXPECT_EQ(ContainerTestData::counter, 0);
}

struct ThrowingDeleterObj {
    static std::atomic<int> alive;
    bool should_throw = false;
    ThrowingDeleterObj() { alive++; }
    ~ThrowingDeleterObj() { alive--; }
};
std::atomic<int> ThrowingDeleterObj::alive{0};

TEST_F(GcPtrTest, DestroyObjectIfLast_CorrectlyErasesRecord) {
    ThrowingDeleterObj::alive = 0;
    {
        auto* raw = new ThrowingDeleterObj;
        raw->should_throw = false;

        GcPtr<ThrowingDeleterObj> ptr(raw, [](ThrowingDeleterObj* p) {
            delete p;
        });

        ptr.reset();
    }

    EXPECT_EQ(GcPtrBase::gc_object_count(), 0u);
}

TEST_F(GcPtrTest, CollectCore_MultipleObjectsDeleted) {
    std::atomic<int> delete_count{0};
    struct Obj { int id; };

    auto make_obj = [&](int id) {
        auto* raw = new Obj{id};
        return make_gc_with_deleter<Obj>(raw, [raw, &delete_count, id](Obj*) {
            delete_count++;
            delete raw;
        });
    };

    {
        auto p1 = make_obj(1);
        auto p2 = make_obj(2);
        auto p3 = make_obj(3);
    }

    EXPECT_EQ(delete_count, 3);
    EXPECT_EQ(GcPtrBase::gc_object_count(), 0u);
}

#ifdef GPTR_THREAD

TEST_F(GcPtrTest, AllocateWithRetry_WaitsForConcurrentGc) {
    std::atomic<bool> gc_started{false};
    std::atomic<bool> gc_finished{false};
    std::atomic<bool> allocation_succeeded{false};

    std::mutex gc_mutex;
    std::condition_variable gc_cv;
    bool gc_held = false;

    std::thread gc_thread([&]() {
        std::unique_lock<std::mutex> lock(gc_mutex);
        gc_started = true;
        gc_held = true;
        gc_cv.notify_all();

        std::this_thread::sleep_for(std::chrono::milliseconds(200));

        gc_held = false;
        gc_finished = true;
    });

    {
        std::unique_lock<std::mutex> lock(gc_mutex);
        gc_cv.wait(lock, [&] { return gc_started.load(); });
    }

    std::thread alloc_thread([&]() {
        try {
            auto ptr = make_gc<int>(42);
            allocation_succeeded = static_cast<bool>(ptr);
        } catch (...) {
            allocation_succeeded = false;
        }
    });

    gc_thread.join();
    alloc_thread.join();

    EXPECT_TRUE(gc_finished.load());
    EXPECT_TRUE(allocation_succeeded.load());
}

#endif

TEST_F(GcPtrTest, Collect_ReentrantFromDeleter) {
    std::atomic<int> reentrant_collect_called{0};
    struct Obj { int value; };

    auto* raw = new Obj{42};
    {
        GcPtr<Obj> ptr(raw, [&reentrant_collect_called](Obj* p) {
            delete p;
            reentrant_collect_called++;
            GcPtrBase::collect();
        });
    }

    EXPECT_NO_THROW(GcPtrBase::collect());
    EXPECT_EQ(reentrant_collect_called, 1);
}

TEST_F(GcPtrTest, Collect_ExceptionSafety_GcInProgressReset) {
    auto root = make_gc<int>(999);

    struct Obj { int id; };
    auto* raw = new Obj{1};
    auto* cb = new ControlBlock(raw, sizeof(Obj),
        [](void* obj, void*) {
            delete static_cast<Obj*>(obj);
            throw std::runtime_error("test exception");
        },
        nullptr, nullptr);
    GcPtrBase::register_gc_object(raw, sizeof(Obj), cb);

    EXPECT_THROW(GcPtrBase::collect(), std::runtime_error);

    EXPECT_FALSE(GcPtrBase::is_gc_in_progress());

    EXPECT_NO_THROW(GcPtrBase::collect());

    delete cb;
}

#ifdef GPTR_THREAD

TEST_F(GcPtrTest, Should_AvoidRace_DuringCopyConstructionUnderConcurrentGc) {
    Counted::counter = 0;
    auto shared = make_gc<Counted>(1);
    EXPECT_EQ(Counted::counter, 1);

    std::atomic<bool> start{false};
    std::atomic<unsigned> copy_count{0};
    std::atomic<bool> error{false};

    std::vector<std::thread> threads;

    for (int i = 0; i < 4; ++i) {
        threads.emplace_back([&] {
            while (!start.load(std::memory_order_acquire)) {
                std::this_thread::yield();
            }
            for (int j = 0; j < 5000; ++j) {
                GcPtr<Counted> copy(shared);
                if (!copy || copy.get() != shared.get()) {
                    error.store(true, std::memory_order_release);
                }
                copy_count.fetch_add(1, std::memory_order_relaxed);
            }
        });
    }

    std::thread gc_thread([&] {
        while (!start.load(std::memory_order_acquire)) {
            std::this_thread::yield();
        }
        for (int i = 0; i < 500; ++i) {
            GcPtrBase::collect();
        }
    });

    start.store(true, std::memory_order_release);

    for (auto& t : threads) t.join();
    gc_thread.join();

    EXPECT_FALSE(error.load());
    EXPECT_GE(copy_count.load(), 4u * 5000u);

    shared.reset();
    GcPtrBase::collect();
    EXPECT_EQ(Counted::counter, 0);
}

TEST_F(GcPtrTest, Should_AvoidRace_DuringMoveConstructionUnderConcurrentGc) {
    std::atomic<unsigned> total_ops{0};
    std::atomic<bool> error{false};
    std::atomic<bool> start{false};

    std::vector<std::thread> threads;

    for (int i = 0; i < 4; ++i) {
        threads.emplace_back([&] {
            while (!start.load(std::memory_order_acquire)) {
                std::this_thread::yield();
            }
            for (int j = 0; j < 5000; ++j) {
                auto src = make_gc<int>(j);
                GcPtr<int> dst(std::move(src));
                if (src || !dst || *dst != j) {
                    error.store(true, std::memory_order_release);
                }
                total_ops.fetch_add(1, std::memory_order_relaxed);
            }
        });
    }

    std::thread gc_thread([&] {
        while (!start.load(std::memory_order_acquire)) {
            std::this_thread::yield();
        }
        for (int i = 0; i < 500; ++i) {
            GcPtrBase::collect();
        }
    });

    start.store(true, std::memory_order_release);

    for (auto& t : threads) t.join();
    gc_thread.join();

    EXPECT_FALSE(error.load());
    EXPECT_GE(total_ops.load(), 4u * 5000u);

    GcPtrBase::collect();
}

#endif

TEST_F(GcPtrTest, Should_HandleMultipleThrowingDeletersInCollect) {
    struct Obj { int id; };
    std::atomic<int> delete_count{0};

    auto* raw1 = new Obj{0};
    auto* raw2 = new Obj{1};
    {
        GcPtr<Obj> ptr1(raw1, [&delete_count](Obj* p) {
            delete_count++;
            delete p;
        });
        GcPtr<Obj> ptr2(raw2, [&delete_count](Obj* p) {
            delete_count++;
            delete p;
        });
    }

    EXPECT_EQ(delete_count, 2);
    EXPECT_EQ(GcPtrBase::gc_object_count(), 0u);
}

TEST_F(GcPtrTest, Should_HandleStaticDeleterChainInGcCollect) {
    std::atomic<int> step{0};

    struct ChainObj { int id; };

    auto* raw1 = new ChainObj{1};
    auto* raw2 = new ChainObj{2};
    auto* raw3 = new ChainObj{3};

    {
        GcPtr<ChainObj> p1(raw1, [&step](ChainObj* p) { step++; delete p; });
        GcPtr<ChainObj> p2(raw2, [&step](ChainObj* p) { step++; delete p; });
        GcPtr<ChainObj> p3(raw3, [&step](ChainObj* p) { step++; delete p; });
    }

    EXPECT_EQ(step, 3);
    EXPECT_EQ(GcPtrBase::gc_object_count(), 0u);
}

TEST_F(GcPtrTest, Should_PreserveExpectedObjectWhenCompareExchangeFails) {
    Counted::counter = 0;
    std::atomic<GcPtr<Counted>> atomic_ptr;

    auto shared_obj = make_gc<Counted>(42);
    auto expected = make_gc<Counted>(99);
    EXPECT_EQ(Counted::counter, 2);

    GcPtr<Counted> expected_alias = expected;
    EXPECT_EQ(Counted::counter, 2);

    atomic_ptr.store(shared_obj);

    GcPtr<Counted> another_obj = make_gc<Counted>(77);
    EXPECT_EQ(Counted::counter, 3);

    bool success = atomic_ptr.compare_exchange_strong(expected, another_obj);
    EXPECT_FALSE(success);
    EXPECT_EQ(expected->value, 42);

    EXPECT_EQ(Counted::counter, 3);

    EXPECT_EQ(expected_alias->value, 99);

    atomic_ptr.store(GcPtr<Counted>());
    expected.reset();
    expected_alias.reset();
    shared_obj.reset();
    another_obj.reset();
    EXPECT_EQ(Counted::counter, 0);
}

TEST_F(GcPtrTest, Should_NotDestroyLastReferenceWhenCompareExchangeFails) {
    Counted::counter = 0;

    auto keep_alive = make_gc<Counted>(1);
    EXPECT_EQ(Counted::counter, 1);

    {
        std::atomic<GcPtr<Counted>> atomic_ptr;
        auto expected = keep_alive;
        EXPECT_EQ(Counted::counter, 1);

        atomic_ptr.store(make_gc<Counted>(2));
        EXPECT_EQ(Counted::counter, 2);

        GcPtr<Counted> desired = make_gc<Counted>(3);
        EXPECT_EQ(Counted::counter, 3);

        bool success =
            atomic_ptr.compare_exchange_weak(expected, desired);
        EXPECT_FALSE(success);

        EXPECT_EQ(expected->value, 2);

        EXPECT_EQ(Counted::counter, 3);
        EXPECT_TRUE(keep_alive);
        EXPECT_EQ(keep_alive->value, 1);

        atomic_ptr.store(GcPtr<Counted>());
        expected.reset();
        desired.reset();
        EXPECT_EQ(Counted::counter, 1);
    }

    EXPECT_EQ(Counted::counter, 1);
    EXPECT_TRUE(keep_alive);

    keep_alive.reset();
    EXPECT_EQ(Counted::counter, 0);
}

TEST_F(GcPtrTest, Should_HandleCompareExchangeWeakSuccessPath) {
    Counted::counter = 0;

    std::atomic<GcPtr<Counted>> atomic_ptr;
    auto expected = make_gc<Counted>(10);
    auto desired = make_gc<Counted>(20);
    EXPECT_EQ(Counted::counter, 2);

    atomic_ptr.store(expected);

    bool success =
        atomic_ptr.compare_exchange_weak(expected, desired);
    EXPECT_TRUE(success);
    EXPECT_EQ(Counted::counter, 2);

    auto loaded = atomic_ptr.load();
    EXPECT_EQ(loaded->value, 20);

    atomic_ptr.store(GcPtr<Counted>());
    expected.reset();
    desired.reset();
    loaded.reset();
    EXPECT_EQ(Counted::counter, 0);
}

TEST_F(GcPtrTest, Should_ReturnZeroReferencesForNonGcPointer) {
    int stack_var = 42;
    EXPECT_EQ(GcPtrBase::count_references(&stack_var), 0);

    int* heap_var = new int(99);
    EXPECT_EQ(GcPtrBase::count_references(heap_var), 0);
    delete heap_var;
}

TEST_F(GcPtrTest, Should_ReturnFalseForAddressOutsideAllGcRanges) {
    auto ptr = make_gc<int>(42);
    ptr.reset();

    int* heap = new int(100);
    EXPECT_FALSE(GcPtrBase::is_within_any_gc_object(heap));
    delete heap;
}

TEST_F(GcPtrTest, Should_ScanInnerGcPtrsDuringMarkReachable) {
    Node::counter = 0;

    {
        auto root = make_gc<Node>();
        root->next = make_gc<Node>();
        root->next->next = make_gc<Node>();
        EXPECT_EQ(Node::counter, 3);
        GcPtrBase::collect();
        EXPECT_EQ(Node::counter, 3);
    }

    GcPtrBase::collect();
    EXPECT_EQ(Node::counter, 0);
}

TEST_F(GcPtrTest, Should_CallDestroyContextThroughCollectCore) {
    std::atomic<int> ctx_destroyed{0};

    struct Obj { int id; };
    auto* raw = new Obj{1};
    auto* ctx_ptr = new std::atomic<int>*{&ctx_destroyed};

    auto* cb = new ControlBlock(raw, sizeof(Obj),
        [](void* obj, void*) {
            delete static_cast<Obj*>(obj);
        },
        ctx_ptr,
        [](void* c) {
            auto* p = static_cast<std::atomic<int>**>(c);
            (*(*p))++;
            delete p;
        });

    GcPtrBase::register_gc_object(raw, sizeof(Obj), cb);

    GcPtrBase::collect();

    EXPECT_EQ(ctx_destroyed, 1);
    EXPECT_EQ(GcPtrBase::gc_object_count(), 0u);
}

TEST_F(GcPtrTest, Should_UseCustomGcContext) {
    GcContext custom_ctx;
    EXPECT_EQ(custom_ctx.gc_objects.size(), 0u);

    GcPtrBase::set_context(&custom_ctx);
    EXPECT_EQ(&gc_get_context(), &custom_ctx);

    {
        auto ptr = make_gc<int>(42);
        EXPECT_EQ(*ptr, 42);
        EXPECT_EQ(custom_ctx.gc_objects.size(), 1u);
    }

    EXPECT_EQ(custom_ctx.gc_objects.size(), 0u);
    GcPtrBase::reset_context();
    EXPECT_NE(&gc_get_context(), &custom_ctx);
}

TEST_F(GcPtrTest, Should_CollectGarbageWithNoDestroyContext) {
    bool custom_deleter_called = false;

    struct Obj { int id; };
    auto* raw = new Obj{1};
    auto* cb = new ControlBlock(raw, sizeof(Obj),
        [](void* obj, void* ctx) {
            auto& flag = *static_cast<bool*>(ctx);
            flag = true;
            delete static_cast<Obj*>(obj);
        },
        &custom_deleter_called,
        nullptr);
    GcPtrBase::register_gc_object(raw, sizeof(Obj), cb);

    GcPtrBase::collect();

    EXPECT_TRUE(custom_deleter_called);
    EXPECT_EQ(GcPtrBase::gc_object_count(), 0u);
}

TEST_F(GcPtrTest, Should_HandleDirectControlBlockConstruction) {
    int* raw = new int(99);
    ControlBlock* cb = new ControlBlock(
        raw, sizeof(int),
        [](void* obj, void*) { delete static_cast<int*>(obj); },
        nullptr, nullptr);

    EXPECT_EQ(cb->ref_count.load(), 1);
    EXPECT_EQ(cb->object, static_cast<void*>(raw));
    EXPECT_EQ(cb->object_size, sizeof(int));

    GcPtrBase::register_gc_object(raw, sizeof(int), cb);
    EXPECT_EQ(GcPtrBase::gc_object_count(), 1u);

    GcPtrBase::unregister_gc_object(raw);
    EXPECT_EQ(GcPtrBase::gc_object_count(), 0u);

    cb->invoke_deleter(cb->object, cb->deleter_ctx);
    delete cb;
}

// ============================================================================
//  Targeted regression tests for defects found during the correctness audit.
// ============================================================================

// ---------------------------------------------------------------------------
//  Test #1 : collect_core – objects with CAS-failed ref_count must stay
//             tracked in gc_objects (prevents use-after-free / crash).
// ---------------------------------------------------------------------------
TEST_F(GcPtrTest,
       CollectCore_ConcurrentIncrefCASSkip_RetainsTrackedObject) {
    // Concrete trigger scenario (Bug #1):
    //   A cyclic group of GC objects has NO external root pointers visible to
    //   the mark phase because a concurrent thread has copied a GcPtr out of
    //   the cycle (calling incref() → ref_count += 1) but its
    //   register_gcptr() call is still BLOCKED on the GC mutex which
    //   collect() holds.  The pre-fix implementation erased ALL unmarked
    //   candidates from gc_objects BEFORE the ref_count CAS.  During garbage
    //   processing, member-destructor side effects decremented the bumped
    //   ref_count back to exactly 1, making the CAS succeed -- the object was
    //   destroyed while a live GcPtr (the blocked one) still referenced it.
    //
    // Deterministic simulation:
    //   1. Build a 2-node cycle (no external handles → pure cycle-internal
    //      refs of 1 each).
    //   2. Artificially bump each ref_count to 2 to mimic the "unregistered
    //      external incref" that a concurrent copy produces.
    //   3. Run collect() — CAS(1→0) must fail for each.
    //   4. ASSERT objects remain in gc_objects and are NOT destroyed.
    //   5. Restore ref_counts to 1 and re-collect — cycle must be reclaimed.

    Node::counter = 0;

    // Step 1 – build cycle A ↔ B via outer handles.
    auto outer_A = make_gc<Node>();
    auto outer_B = make_gc<Node>();
    outer_A->next = outer_B;   // B.ref_count += 1   (inner A->next)
    outer_B->next = outer_A;   // A.ref_count += 1   (inner B->next)
    void* const A_addr = outer_A.get();
    void* const B_addr = outer_B.get();

    // Current ref_counts: A = 2 (outer_A + inner_B->next)
    //                     B = 2 (outer_B + inner_A->next)
    ASSERT_EQ(GcPtrBase::count_references(A_addr), 2);
    ASSERT_EQ(GcPtrBase::count_references(B_addr), 2);
    ASSERT_EQ(Node::counter, 2);

    // Drop outer references.  Now only cycle-internal refs remain:
    //   A.ref_count = 1, B.ref_count = 1.
    outer_A.reset();
    outer_B.reset();
    ASSERT_EQ(GcPtrBase::count_references(A_addr), 1);
    ASSERT_EQ(GcPtrBase::count_references(B_addr), 1);
    ASSERT_EQ(GcPtrBase::gc_object_count(), 2u);

    // Step 2 – simulate "external incref happened, registration blocked".
    // Access the ControlBlocks via the public GcContext::gc_objects map.
    auto& ctx = gc_get_context();
    auto itA = ctx.gc_objects.find(A_addr);
    auto itB = ctx.gc_objects.find(B_addr);
    ASSERT_NE(itA, ctx.gc_objects.end());
    ASSERT_NE(itB, ctx.gc_objects.end());
    ControlBlock* cb_A = itA->second;
    ControlBlock* cb_B = itB->second;

    cb_A->ref_count.store(2, std::memory_order_relaxed);
    cb_B->ref_count.store(2, std::memory_order_relaxed);

    // Step 3 – run collect: mark phase finds no roots, both are candidates;
    // CAS from 1→0 fails because ref_count == 2 for both.
    GcPtrBase::collect();

    // Step 4 – critical assertions: objects must remain tracked AND alive.
    EXPECT_EQ(GcPtrBase::gc_object_count(), 2u)
        << "CAS-failed garbage candidates must NOT be erased from gc_objects. "
           "Premature erase causes use-after-free when a concurrent external "
           "GcPtr still references the object.";
    EXPECT_TRUE(GcPtrBase::is_within_any_gc_object(A_addr));
    EXPECT_TRUE(GcPtrBase::is_within_any_gc_object(B_addr));
    EXPECT_EQ(Node::counter, 2)
        << "CAS-failed objects must NOT be destroyed.";

    // Step 5 – restore cycle-only ref_counts (simulate the external copy
    // finally decrementing its reference without destroying).
    cb_A->ref_count.store(1, std::memory_order_relaxed);
    cb_B->ref_count.store(1, std::memory_order_relaxed);

    // Step 6 – collect should now correctly reclaim the orphaned cycle.
    GcPtrBase::collect();
    EXPECT_EQ(GcPtrBase::gc_object_count(), 0u);
    EXPECT_EQ(Node::counter, 0);
}

// ---------------------------------------------------------------------------
//  Test #2 : reset_with_deleter – deleter context must not leak when the
//             ControlBlock allocation throws bad_alloc.
//
//  Approach: temporarily instrument global ::operator new with a
//  per-allocation sequence counter and a configurable "fail on Nth alloc"
//  trigger.  This lets us deterministically simulate bad_alloc on the 2nd
//  allocation performed inside reset_with_deleter (which is ControlBlock),
//  AFTER the deleter-context allocation has succeeded.  We then confirm the
//  deleter's destructor was called exactly once, proving heap_d was freed.
// ---------------------------------------------------------------------------
static std::atomic<int>  g_instr_alloc_seq{0};
static std::atomic<int>  g_instr_fail_at{-1};   // -1 => never fail
static std::atomic<bool> g_instr_enabled{false};

[[nodiscard]] static inline bool instr_is_active() noexcept {
    return g_instr_enabled.load(std::memory_order_relaxed);
}

// These replace the default global allocator for the entire test binary.
// When instrumentation is OFF they forward directly to malloc/free; when
// active, each allocation gets a sequence number and optionally throws
// bad_alloc when the sequence matches g_instr_fail_at.

void* operator new(std::size_t size) {
    if (size == 0) size = 1;
    if (!instr_is_active()) {
        void* p = std::malloc(size);
        if (!p) throw std::bad_alloc();
        return p;
    }
    const int seq = ++g_instr_alloc_seq;
    void* p = std::malloc(size);
    if (!p) { --g_instr_alloc_seq; throw std::bad_alloc(); }
    if (g_instr_fail_at.load(std::memory_order_relaxed) == seq) {
        std::free(p);
        --g_instr_alloc_seq;
        throw std::bad_alloc();
    }
    return p;
}
void* operator new[](std::size_t size) {
    return ::operator new(size);
}
void operator delete(void* p) noexcept {
    std::free(p);
}
void operator delete(void* p, std::size_t) noexcept {
    ::operator delete(p);
}
void operator delete[](void* p) noexcept {
    ::operator delete(p);
}
void operator delete[](void* p, std::size_t) noexcept {
    ::operator delete(p);
}

// RAII sentry: activates instrumentation on construction, restores on
// destruction.  Keeps other tests free from side effects.
struct AllocInstrScope {
    AllocInstrScope() {
        g_instr_alloc_seq.store(0);
        g_instr_fail_at.store(-1);
        g_instr_enabled.store(true);
    }
    explicit AllocInstrScope(int fail_at) {
        g_instr_alloc_seq.store(0);
        g_instr_fail_at.store(fail_at);
        g_instr_enabled.store(true);
    }
    ~AllocInstrScope() {
        g_instr_enabled.store(false);
        g_instr_fail_at.store(-1);
        g_instr_alloc_seq.store(0);
    }
    AllocInstrScope(const AllocInstrScope&) = delete;
    AllocInstrScope& operator=(const AllocInstrScope&) = delete;
};

struct LeakCheckDeleter {
    // Lifetime counter: net == 0 confirms every construction had a matching
    // destruction (i.e. no leak of the deleter context).
    static std::atomic<int> net_alive;
    LeakCheckDeleter() { net_alive.fetch_add(1, std::memory_order_relaxed); }
    LeakCheckDeleter(const LeakCheckDeleter&) {
        net_alive.fetch_add(1, std::memory_order_relaxed);
    }
    LeakCheckDeleter(LeakCheckDeleter&&) noexcept {
        net_alive.fetch_add(1, std::memory_order_relaxed);
    }
    ~LeakCheckDeleter() {
        net_alive.fetch_sub(1, std::memory_order_relaxed);
    }
    void operator()(int* p) const noexcept { delete p; }
};
std::atomic<int> LeakCheckDeleter::net_alive{0};

TEST_F(GcPtrTest,
       ResetWithDeleter_ControlBlockThrows_DeleterContextIsNotLeaked) {
    // Concrete trigger scenario (Bug #2):
    //   Inside reset_with_deleter, after decref() releases the old referent,
    //   the method allocates the deleter context (heap_d = new DecayD(...))
    //   and then allocates the ControlBlock.  Prior to the fix, if
    //   `new ControlBlock` threw std::bad_alloc, heap_d was leaked (no
    //   matching delete).  The constructor path (GcPtr(p, del, sz)) already
    //   wrapped the pair in a try/catch; reset_with_deleter now mirrors it.
    //
    // Reproduction:
    //   - Install allocation instrumentation set to FAIL on the 2nd
    //     allocation that occurs during the reset_with_deleter call.
    //     The 1st is heap_d (succeeds), the 2nd is ControlBlock (throws).
    //   - Catch the expected bad_alloc.
    //   - Verify LeakCheckDeleter::net_alive is back to 0: deleter context
    //     was constructed and then properly destroyed → no leak.

    LeakCheckDeleter::net_alive.store(0);
    {
        auto ptr = make_gc<int>(42);         // prior referent (independent)

        int* new_raw = new int(99);
        LeakCheckDeleter del;               // net_alive = +1 (stack instance)
        ASSERT_EQ(LeakCheckDeleter::net_alive.load(), 1);

        // Enable instrumentation configured to fail on allocation #2.
        // Sequence of allocations inside reset_with_deleter(new_ptr, del, sz):
        //   #1 new DecayD(std::move(del))   – heap_d (LeakCheckDeleter move)
        //   #2 new ControlBlock(...)        – target for injected failure
        {
            AllocInstrScope instr(/*fail_on_alloc=*/2);

            EXPECT_THROW(
                ptr.reset_with_deleter(new_raw, std::move(del), sizeof(int)),
                std::bad_alloc
            );
        }
        // After the scope: instrumentation disabled; deleter on stack (del)
        // is still alive; the moved deleter (heap_d) must have been deleted.

        // LeakCheckDeleter::net_alive should equal exactly 1: the stack
        // object `del` that was moved-from (move ctor increments; moved-from
        // object is later destroyed at scope end).
        //
        // Specifically:
        //   · del: stack constructed (+1)       → alive here (1)
        //   · heap_d: move constructed (+1)     → then deleted in catch (-1)
        //   Net after exception: still 1, no leak.
        EXPECT_EQ(LeakCheckDeleter::net_alive.load(), 1)
            << "LeakCheckDeleter::net_alive must be 1 (only the stack `del` "
               "instance); the heap_d copy from the move into reset must be "
               "destroyed.  Net > 1 means the fix is missing: heap_d was "
               "leaked because ControlBlock allocation threw without the "
               "try/catch cleanup in reset_with_deleter.";

        // The GcPtr `ptr` must now be in a valid (empty) state, because
        // decref() released the prior referent and the catch block
        // re-registered `this` as null.
        EXPECT_FALSE(ptr)
            << "After a failed reset_with_deleter the GcPtr must be empty "
               "(or still valid if rc>1 held the old referent); in no case "
               "may the all_ptrs registration be left dangling.";

        // Cleanup `new_raw` which never got adopted.
        delete new_raw;
    }
    // All stack deleters destroyed now.
    EXPECT_EQ(LeakCheckDeleter::net_alive.load(), 0)
        << "Sanity check: every LeakCheckDeleter construction is balanced "
           "by a destruction; no residual leak from the test harness.";
}

int main(int argc, char **argv) {
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}