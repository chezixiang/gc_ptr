#include <gtest/gtest.h>
#include <atomic>
#define GC_PTR_EXPOSE_INTERNALS
#define GC_PTR_IMPLEMENTATION
#include "../gc_ptr.hpp"

namespace {

struct SharedObj {
    static std::atomic<int> counter;
    int id;
    SharedObj(int i = 0) : id(i) { counter++; }
    ~SharedObj() { counter--; }
};
std::atomic<int> SharedObj::counter{0};

struct CycleNode {
    static std::atomic<int> counter;
    int id;
    GcPtr<CycleNode> next;
    GcPtr<SharedObj> shared;
    CycleNode(int i = 0) : id(i) { counter++; }
    ~CycleNode() { counter--; }
};
std::atomic<int> CycleNode::counter{0};

TEST(BugTest, GarbageObjectWithHighRefCount_StaysInGcObjects) {
    SharedObj::counter = 0;

    GcContext ctx;
    GcPtrBase::set_context(&ctx);

    auto* raw = new SharedObj(42);
    auto* cb = new ControlBlock(
        raw, sizeof(SharedObj),
        [](void* obj, void*) { delete static_cast<SharedObj*>(obj); },
        nullptr, nullptr);

    cb->ref_count.store(5, std::memory_order_relaxed);

    GcPtrBase::register_gc_object(raw, sizeof(SharedObj), cb);

    EXPECT_EQ(SharedObj::counter, 1);
    EXPECT_EQ(ctx.gc_objects.size(), 1u);

    GcPtrBase::collect();

    EXPECT_EQ(ctx.gc_objects.size(), 1u)
        << "Object with ref_count != 1 must stay in gc_objects";
    EXPECT_EQ(SharedObj::counter, 1)
        << "Object with ref_count != 1 must not be deleted";

    cb->ref_count.store(1, std::memory_order_relaxed);
    GcPtrBase::collect();

    EXPECT_EQ(ctx.gc_objects.size(), 0u)
        << "Object with ref_count == 1 should be collected on next GC";
    EXPECT_EQ(SharedObj::counter, 0);

    GcPtrBase::reset_context();
}

static void createCycleWithSharedChild(GcContext& ctx) {
    GcPtrBase::set_context(&ctx);
    auto a = make_gc<CycleNode>(1);
    auto b = make_gc<CycleNode>(2);
    auto shared = make_gc<SharedObj>(42);
    a->next = b;
    b->next = a;
    a->shared = shared;
    b->shared = shared;
}

TEST(BugTest, SharedChildInCyclicGarbage_CollectedInTwoPasses) {
    SharedObj::counter = 0;
    CycleNode::counter = 0;

    GcContext ctx;
    createCycleWithSharedChild(ctx);

    EXPECT_EQ(CycleNode::counter, 2);
    EXPECT_EQ(SharedObj::counter, 1);
    EXPECT_EQ(ctx.gc_objects.size(), 3u);

    GcPtrBase::collect();

    EXPECT_EQ(CycleNode::counter, 0) << "Cycle nodes should be collected in first pass";
    EXPECT_EQ(SharedObj::counter, 1) << "Shared child survives first pass (ref_count > 1 initially";
    EXPECT_EQ(ctx.gc_objects.size(), 1u) << "Shared child stays tracked in gc_objects";

    GcPtrBase::collect();

    EXPECT_EQ(SharedObj::counter, 0) << "Shared child collected in second pass";
    EXPECT_EQ(ctx.gc_objects.size(), 0u) << "All gone after second pass";

    GcPtrBase::reset_context();
}

struct ThreeNodeCycle {
    static std::atomic<int> counter;
    int id;
    GcPtr<ThreeNodeCycle> next;
    GcPtr<SharedObj> shared;
    ThreeNodeCycle(int i) : id(i) { counter++; }
    ~ThreeNodeCycle() { counter--; }
};
std::atomic<int> ThreeNodeCycle::counter{0};

static void createThreeNodeCycleWithSharedChild(GcContext& ctx) {
    GcPtrBase::set_context(&ctx);
    auto a = make_gc<ThreeNodeCycle>(1);
    auto b = make_gc<ThreeNodeCycle>(2);
    auto c = make_gc<ThreeNodeCycle>(3);
    auto shared = make_gc<SharedObj>(100);

    a->next = b;
    b->next = c;
    c->next = a;
    a->shared = shared;
    b->shared = shared;
    c->shared = shared;
}

TEST(BugTest, SharedChildInThreeNodeCycle_CollectedEventually) {
    SharedObj::counter = 0;
    ThreeNodeCycle::counter = 0;

    GcContext ctx;
    createThreeNodeCycleWithSharedChild(ctx);

    EXPECT_EQ(ThreeNodeCycle::counter, 3);
    EXPECT_EQ(SharedObj::counter, 1);
    EXPECT_EQ(ctx.gc_objects.size(), 4u);

    int passes = 0;
    size_t prev_count;
    do {
        prev_count = ctx.gc_objects.size();
        GcPtrBase::collect();
        passes++;
    } while (ctx.gc_objects.size() < prev_count && prev_count > 0 && passes < 10);

    EXPECT_EQ(ThreeNodeCycle::counter, 0);
    EXPECT_EQ(SharedObj::counter, 0);
    EXPECT_EQ(ctx.gc_objects.size(), 0u) << "All objects should be collected eventually";
    EXPECT_LE(passes, 4) << "Should not need too many passes";

    GcPtrBase::reset_context();
}

}

int main(int argc, char **argv) {
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}
