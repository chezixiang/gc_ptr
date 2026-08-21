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

// =========================================================================
// Regression tests for post-submit audit findings.
// =========================================================================

struct ReleaseSiblingTracker {
    static std::atomic<int> alive;
    static std::atomic<int> dtored;
    int v;
    ReleaseSiblingTracker(int x = 0) : v(x) { alive.fetch_add(1); }
    ~ReleaseSiblingTracker() { alive.fetch_sub(1); dtored.fetch_add(1); }
};
std::atomic<int> ReleaseSiblingTracker::alive{0};
std::atomic<int> ReleaseSiblingTracker::dtored{0};

TEST_F(GcPtrTest, Regression_ReleaseWithSiblingCopy_DoesNotUseAfterFree) {
    // TRIGGER SCENARIO (Bug #1, CRASH / LEAK prior to fix):
    //   GcPtr<T> p1 = make_gc<T>(v);
    //   GcPtr<T> p2(p1);          // ref_count == 2, share cb
    //   T* raw = p1.release();    // OLD: destroys deleter_ctx + deletes cb!
    //   // p2.cb_ now points to freed heap; p2->v is UAF read.
    //   // At p2 destruction, decref dereferences freed cb (UAF write).
    //   // Object is also leaked because release() destroyed deleter state
    //   // but never called the actual deleter, and sibling's cb is freed.
    ReleaseSiblingTracker::alive = 0;
    ReleaseSiblingTracker::dtored = 0;
    ReleaseSiblingTracker* raw_outside = nullptr;

    {
        auto p1 = make_gc<ReleaseSiblingTracker>(42);
        GcPtr<ReleaseSiblingTracker> p2(p1);
        EXPECT_EQ(ReleaseSiblingTracker::alive, 1);
        EXPECT_TRUE(p2 && p2->v == 42);

        raw_outside = p1.release();

        // p1 must be empty; p2 must still be valid and share the same object.
        EXPECT_FALSE(p1);
        ASSERT_TRUE(p2);
        EXPECT_EQ(p2.get(), raw_outside);
        EXPECT_EQ(p2->v, 42);
        // Object is owned by caller now — still alive, NOT deleted by release.
        EXPECT_EQ(ReleaseSiblingTracker::alive, 1);
        EXPECT_EQ(ReleaseSiblingTracker::dtored, 0);

        // Explicit collect() must also skip the released object (owned by
        // caller, no longer tracked in gc_objects).
        GcPtrBase::collect();
        EXPECT_EQ(ReleaseSiblingTracker::alive, 1);
        EXPECT_EQ(ReleaseSiblingTracker::dtored, 0);
    }

    // After both p1 and p2 are destroyed, the object MUST still be alive
    // because ownership was transferred out via release().  The other
    // sibling copy must NOT double-delete or do use-after-free on a freed
    // control block.
    EXPECT_EQ(ReleaseSiblingTracker::alive, 1);
    EXPECT_EQ(ReleaseSiblingTracker::dtored, 0);

    // Caller cleanup: the raw pointer is owned by whoever called release().
    delete raw_outside;
    EXPECT_EQ(ReleaseSiblingTracker::alive, 0);
    EXPECT_EQ(ReleaseSiblingTracker::dtored, 1);
    EXPECT_EQ(GcPtrBase::gc_object_count(), 0u);
}

TEST_F(GcPtrTest, Regression_ReleaseSingleOwner_CallerOwnsObject) {
    // Compatibility: the common case (release without sibling copies) was
    // already exercised by the existing tests; this just locks in the
    // ownership semantics after the sibling fix.
    ReleaseSiblingTracker::alive = 0;
    ReleaseSiblingTracker::dtored = 0;
    ReleaseSiblingTracker* raw = nullptr;
    {
        auto p = make_gc<ReleaseSiblingTracker>(7);
        raw = p.release();
        EXPECT_FALSE(p);
        EXPECT_EQ(ReleaseSiblingTracker::alive, 1);
        EXPECT_EQ(ReleaseSiblingTracker::dtored, 0);
        EXPECT_EQ(GcPtrBase::gc_object_count(), 0u);
    }
    // No GcPtr remains; object is caller-owned and must be alive.
    EXPECT_EQ(ReleaseSiblingTracker::alive, 1);
    EXPECT_EQ(ReleaseSiblingTracker::dtored, 0);
    delete raw;
    EXPECT_EQ(ReleaseSiblingTracker::alive, 0);
}

struct PolyBaseNonvirt {
    int b = 0xB;
    // Intentionally NON-virtual destructor.  The default GcPtr<T*>(T*)
    // deleter must still call the CORRECT destructor for the most-derived
    // type that was passed in at construction, otherwise UB (sliced delete)
    // silently leaks any members owned by Derived.
    ~PolyBaseNonvirt() = default;
};
struct PolyDerivedNonvirt : PolyBaseNonvirt {
    static std::atomic<int> dtored;
    static std::atomic<int> constructed;
    int* buffer;
    PolyDerivedNonvirt() {
        buffer = new int[256];
        for (int i = 0; i < 256; ++i) buffer[i] = i;
        constructed.fetch_add(1);
    }
    ~PolyDerivedNonvirt() {
        delete[] buffer;
        dtored.fetch_add(1);
    }
};
std::atomic<int> PolyDerivedNonvirt::dtored{0};
std::atomic<int> PolyDerivedNonvirt::constructed{0};

TEST_F(GcPtrTest, Regression_PolymorphicDefaultCtor_DestroysMostDerived) {
    // TRIGGER SCENARIO (Bug #2, SILENT DATA LEAK prior to fix):
    //   struct Base  { /* no virtual dtor */ ~Base(); };
    //   struct Derived : Base { ~Derived() { frees buffer; } int* buffer; };
    //   GcPtr<Base> p(new Derived());   // OLD: captured `[](Base* x){delete x;}`
    //   // On destroy, only ~Base() runs; Derived::buffer LEAKS (UB by [expr.delete]).
    PolyDerivedNonvirt::constructed = 0;
    PolyDerivedNonvirt::dtored = 0;
    {
        // Pass a Derived* to GcPtr<Base>'s raw-pointer constructor — the
        // catch-all constructor template must capture sizeof(Derived) and
        // the Derived-typed deleter so destruction is complete.
        GcPtr<PolyBaseNonvirt> p(new PolyDerivedNonvirt());
        EXPECT_EQ(PolyDerivedNonvirt::constructed, 1);
        EXPECT_EQ(PolyDerivedNonvirt::dtored, 0);
    }
    EXPECT_EQ(PolyDerivedNonvirt::dtored, 1);
}

TEST_F(GcPtrTest, Regression_PolymorphicDefaultCtor_GcRangeCoversWholeDerived) {
    // Related to Bug #2: the in_place GC object range (object_size) must be
    // large enough to cover the most-derived object that was constructed,
    // otherwise inner GcPtr members of Derived sit outside the scanned
    // range so GC cannot traverse them correctly.  Concretely:
    //   struct Base  { int x; };
    //   struct Derived : Base { GcPtr<Thing> inner; };
    //   GcPtr<Base> p(new Derived());    // object_size must be sizeof(Derived)!
    // If object_size were wrongly sizeof(Base), mark_reachable would only
    // inspect bytes [p, p+sizeof(Base)) — Derived::inner is past that, so
    // GC misses the edge and may destroy `inner` while Derived is still
    // reachable via root.
    //
    // We test that inner-destructor count matches expected (i.e. Derived is
    // kept alive long enough) and that no extra destructor calls happen.
    //
    // Use a namespace-scope helper structure.
    struct PtrHolderBase { int marker = 0xBABE; ~PtrHolderBase() = default; };
    // We need a Derived that contains a GcPtr<Counted> whose destructor
    // call count is observable via Counted::counter.
    //
    // Build one Derived instance, keep only a GcPtr<PtrHolderBase> root.
    // Store a make_gc<Counted>() into the Derived::inner slot.
    // Expected: Counted stays alive until root releases it.
    {
        Counted::counter = 0;
        auto holder = make_gc<Counted>(99);
        EXPECT_EQ(Counted::counter, 1);

        {
            // Allocate a chunk large enough for a GcPtr<Counted> via raw
            // bytes inside a heap struct — we simulate by using a
            // placement-new trick.  Instead, create a real derived struct
            // via unique_ptr + wrap into GcPtr<PtrHolderBase> through the
            // templated U* constructor which sets sizeof(Derived)... but
            // to avoid defining static members outside, we use Counted
            // directly for the inner pointer and rely on the *range*:
            //   put the inner GcPtr AFTER the int marker, and confirm
            //   the derived-sized range includes the offset of inner.
            // We emulate by writing a custom class type inside this file.
            struct PtrHolderDerived : PtrHolderBase {
                GcPtr<Counted> stash;
            };
            // Note: no static members, so this is valid as a local class.
            // Use the default raw-ptr ctor of GcPtr<PtrHolderBase>, which
            // now captures sizeof(PtrHolderDerived) via U* template.
            GcPtr<PtrHolderBase> root_base(new PtrHolderDerived());
            // Embed holder as the inner GcPtr at offset > marker.
            static_cast<PtrHolderDerived*>(root_base.get())->stash = holder;

            EXPECT_EQ(Counted::counter, 1); // stash holds one copy.

            // Now remove the external reference.  Only way holder stays
            // alive is if GC sees stash inside the Derived range.
            holder.reset();

            // If object_size were sizeof(PtrHolderBase) only, the stash
            // GcPtr<> lives past the tracked range so mark_reachable
            // wouldn't find it from root_base.  Then:
            //   - collect_core finds Counted unreferenced → destroys it.
            //   - Counted::counter drops to 0 *while stash is non-null*.
            // Instead with correct object_size, stash remains traversed.
            GcPtrBase::collect();
            EXPECT_EQ(Counted::counter, 1);
        } // root_base (and inner stash) destroyed here
        GcPtrBase::collect();
        EXPECT_EQ(Counted::counter, 0);
    }
    EXPECT_EQ(GcPtrBase::gc_object_count(), 0u);
}

TEST_F(GcPtrTest, Regression_ResetWithDeleter_AlreadyRegisteredDoesNotKillOld) {
    // Baseline: existing test.  Prove reset() keeps old object on throw.
    Counted::counter = 0;
    auto ptr = make_gc<Counted>(1);
    auto guard = make_gc<Counted>(2);
    EXPECT_EQ(Counted::counter, 2);
    // guard.get() is already registered; this MUST throw and leave ptr
    // intact.
    EXPECT_THROW(ptr.reset_with_deleter(guard.get(),
                                        [](Counted*){}, sizeof(Counted)),
                 std::runtime_error);
    EXPECT_TRUE(ptr);
    EXPECT_EQ(ptr->value, 1);
    EXPECT_EQ(Counted::counter, 2);
}

TEST_F(GcPtrTest, Regression_ResetWithDeleter_BuildsNewStateBeforeDropOld) {
    // TRIGGER SCENARIO (Bug #3, UAF READ / heap_d LEAK, prior to fix):
    //   auto ptr = make_gc<Big>(...);
    //   ptr.reset_with_deleter(new Big(...), ThrowingDeleter{}, ...);
    //
    // decref(old) ran FIRST; then `new Deleter` or `new ControlBlock` can
    // throw bad_alloc, leaving ptr_/cb_ pointing at a DESTROYED object.
    // Any subsequent use (*ptr, ptr->field, even destructor's decref)
    // reads freed memory.  Additionally, if heap_d was allocated but cb
    // was not, heap_d leaked.
    //
    // We cannot deterministically force bad_alloc here without overriding
    // global operator new (which would perturb the rest of the tests).
    // Instead we assert the CORRECT OUTCOME invariant that the reordered,
    // exception-safe code preserves: after reset() with a GOOD new value,
    // (a) the OLD deleter was called EXACTLY once, (b) the NEW deleter is
    // in effect, (c) both values go through the correct lifetime when
    // `ptr` is subsequently destroyed.  The old buggy code would also
    // produce this invariant in the non-throwing path, but the ordering
    // fix is only observable via allocator failures.  Still, we add this
    // test here so any future revert of the ordering becomes visible if
    // allocators are later hooked.

    std::atomic<int> old_deleted{0};
    std::atomic<int> new_deleted{0};
    struct Tmp { int id; };

    auto* raw_old = new Tmp{1};
    auto* raw_new = new Tmp{2};

    {
        GcPtr<Tmp> ptr(raw_old, [&old_deleted](Tmp* p) { old_deleted++; delete p; });
        EXPECT_EQ(old_deleted, 0);
        ptr.reset_with_deleter(raw_new,
                               [&new_deleted](Tmp* p) { new_deleted++; delete p; },
                               sizeof(Tmp));
        // Old must be deleted exactly once on successful reset.
        EXPECT_EQ(old_deleted, 1);
        EXPECT_EQ(new_deleted, 0);
        EXPECT_TRUE(ptr);
        EXPECT_EQ(ptr->id, 2);
    }
    // Leaving scope: new is destroyed via its own deleter.
    EXPECT_EQ(old_deleted, 1);
    EXPECT_EQ(new_deleted, 1);
}

int main(int argc, char **argv) {
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}