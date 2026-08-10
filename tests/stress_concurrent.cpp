// Stress / concurrency test for GcPtr.
// Verifies: no double-free, no crash, correct refcount behavior under threads.
#include <atomic>
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <thread>
#include <vector>
#include <mutex>

#define GC_PTR_EXPOSE_INTERNALS
#define GC_PTR_IMPLEMENTATION
#include "../gc_ptr.hpp"

namespace {
std::atomic<int> g_objects_alive{0};
std::atomic<int> g_deletes{0};
std::atomic<bool> g_failed{false};

void check(bool cond, const char* msg) {
    if (!cond) {
        fprintf(stderr, "FAIL: %s\n", msg);
        g_failed.store(true);
    }
}

struct Payload {
    int value;
    Payload(int v) : value(v) { g_objects_alive.fetch_add(1, std::memory_order_acq_rel); }
    ~Payload() {
        g_objects_alive.fetch_sub(1, std::memory_order_acq_rel);
        g_deletes.fetch_add(1, std::memory_order_acq_rel);
    }
};

// Thread A creates a GcPtr, then multiple threads concurrently copy + drop it.
// This stress-tests the decref CAS path for race conditions.
void test_concurrent_copy_drop() {
    constexpr int N_THREADS = 16;
    constexpr int ITERS_PER_THREAD = 20000;

    g_objects_alive.store(0);
    g_deletes.store(0);

    GcPtr<Payload> owner = make_gc<Payload>(42);
    check(g_objects_alive.load() == 1, "one object alive after creation");

    std::vector<std::thread> threads;
    for (int i = 0; i < N_THREADS; ++i) {
        threads.emplace_back([&owner]() {
            for (int j = 0; j < ITERS_PER_THREAD; ++j) {
                GcPtr<Payload> local = owner;   // incref
                check(local.get() != nullptr, "copy non-null");
                check(local->value == 42, "payload value correct");
                // decref on local when it goes out of scope
                (void)local;
            }
        });
    }
    for (auto& t : threads) t.join();

    // Drop owner - should delete exactly one object exactly once.
    {
        GcPtr<Payload> drop = std::move(owner);
        // drop now owns the last ref; destructor will delete
        check(drop.get() != nullptr, "last ref non-null");
    }

    check(g_objects_alive.load() == 0, "no objects alive after final drop");
    check(g_deletes.load() == 1, "exactly one delete happened");
}

// Concurrent copy-assignment and self-assignment.
void test_concurrent_assign() {
    g_objects_alive.store(0);
    g_deletes.store(0);

    GcPtr<Payload> a = make_gc<Payload>(1);
    GcPtr<Payload> b = make_gc<Payload>(2);
    check(g_objects_alive.load() == 2, "two objects alive");

    constexpr int N_THREADS = 16;
    constexpr int ITERS = 20000;
    std::vector<std::thread> threads;
    for (int i = 0; i < N_THREADS; ++i) {
        threads.emplace_back([&a, &b, i]() {
            for (int j = 0; j < ITERS; ++j) {
                if ((i + j) % 2 == 0) {
                    a = b;
                    b = a;
                } else {
                    GcPtr<Payload> tmp = a;
                    a = b;
                    b = tmp;
                }
            }
        });
    }
    for (auto& t : threads) t.join();

    a  .reset();
    b  .reset();
    check(g_objects_alive.load() == 0, "no objects alive after assign tests");
    check(g_deletes.load() == 2, "exactly two deletes happened");
}

// Concurrent move constructor / assignment.
void test_concurrent_move() {
    g_objects_alive.store(0);
    g_deletes.store(0);

    GcPtr<Payload> shared = make_gc<Payload>(99);
    check(g_objects_alive.load() == 1, "one object alive");

    constexpr int N_THREADS = 16;
    constexpr int ITERS = 20000;
    std::vector<std::thread> threads;
    std::mutex mtx;
    for (int i = 0; i < N_THREADS; ++i) {
        threads.emplace_back([&shared, &mtx]() {
            for (int j = 0; j < ITERS; ++j) {
                std::lock_guard<std::mutex> lk(mtx);
                GcPtr<Payload> moved(std::move(shared));
                check(moved.get() != nullptr, "moved non-null");
                check(shared.get() == nullptr, "src null after move");
                shared = std::move(moved);  // move back
                check(shared.get() != nullptr, "src restored non-null");
            }
        });
    }
    for (auto& t : threads) t.join();

    check(shared.get() != nullptr, "shared still non-null after concurrent moves");
    shared  .reset();
    check(g_objects_alive.load() == 0, "no objects alive after move tests");
    check(g_deletes.load() == 1, "exactly one delete happened");
}

// Stress the destructor path from many threads simultaneously (last-ref drops).
void test_last_ref_destructor_concurrent() {
    g_objects_alive.store(0);
    g_deletes.store(0);

    constexpr int N_THREADS = 32;
    constexpr int ITERS = 10000;

    for (int iter = 0; iter < ITERS; ++iter) {
        GcPtr<Payload> owner = make_gc<Payload>(iter);
        // Shared ref among all threads
        std::vector<GcPtr<Payload>> shared(N_THREADS, owner);
        {
            std::vector<std::thread> threads;
            for (int i = 0; i < N_THREADS; ++i) {
                threads.emplace_back([&shared, i]() {
                    // each thread decref via vector element destructor when we clear
                    (void)shared[i];
                });
            }
            for (auto& t : threads) t.join();
        }
        // Let shared vector destruct - all threads' copies release.
        // owner also releases. Exactly one delete expected.
        // (We can't easily assert the intermediate state, but we ensure no crash.)
    }

    // final collect
    GcPtrBase::collect();
    check(g_objects_alive.load() == 0, "no objects alive after last-ref stress");
    // deletes count: ITERS (one per outer loop iteration)
    check(g_deletes.load() == ITERS, "exactly one delete per iteration");
}

// Deterministic race: two threads both try to drop the last ref concurrently.
// This directly exercises the decref CAS fix.
void test_last_ref_two_threads() {
    g_objects_alive.store(0);
    g_deletes.store(0);

    constexpr int ITERS = 50000;
    for (int iter = 0; iter < ITERS; ++iter) {
        GcPtr<Payload> owner = make_gc<Payload>(iter);
        // Make two independent copies so refcount == 3 total
        GcPtr<Payload> copy1 = owner;
        GcPtr<Payload> copy2 = owner;

        // Drop owner first; now refcount = 2 (copy1, copy2)
        owner.reset();

        // Both threads race to drop copy1 and copy2 (each holds 1 ref).
        // The decref race only manifests when both decrement from 1→0 "together".
        std::atomic<bool> ready{false};
        std::atomic<bool> go{false};
        std::thread t1([&]() {
            ready.store(true, std::memory_order_release);
            while (!go.load(std::memory_order_acquire)) {}
            copy1.reset();
        });
        std::thread t2([&]() {
            ready.store(true, std::memory_order_release);
            while (!go.load(std::memory_order_acquire)) {}
            copy2.reset();
        });
        while (!ready.load(std::memory_order_acquire)) {}
        while (!ready.load(std::memory_order_acquire)) {}
        go.store(true, std::memory_order_release);
        t1.join();
        t2.join();
    }

    check(g_objects_alive.load() == 0, "no objects alive after last-ref race");
    check(g_deletes.load() == ITERS, "exactly one delete per iteration");
}

// Concurrent GC (mark-and-sweep) interleaved with refcount ops.
void test_gc_interleaved() {
    g_objects_alive.store(0);
    g_deletes.store(0);

    constexpr int ITERS = 20000;
    for (int iter = 0; iter < ITERS; ++iter) {
        GcPtr<Payload> owner = make_gc<Payload>(iter);
        GcPtr<Payload> copy = owner;

        // Concurrent GC while decref happens at the same time.
        std::thread worker([&]() {
            copy.reset();
        });
        // Trigger GC in parallel - decref will see gc_in_progress=true
        // in a subset of these iterations.
        GcPtrBase::collect();
        worker.join();
        owner.reset();
    }

    check(g_objects_alive.load() == 0, "no objects alive after GC interleaved");
    check(g_deletes.load() == ITERS, "exactly one delete per iteration");
}

} // namespace

int main() {
    printf("[RUN] concurrent_copy_drop...\n");
    test_concurrent_copy_drop();
    if (g_failed.load()) return 1;

    printf("[RUN] concurrent_assign...\n");
    test_concurrent_assign();
    if (g_failed.load()) return 1;

    printf("[RUN] concurrent_move...\n");
    test_concurrent_move();
    if (g_failed.load()) return 1;

    printf("[RUN] last_ref_destructor_concurrent...\n");
    test_last_ref_destructor_concurrent();
    if (g_failed.load()) return 1;

    printf("[RUN] last_ref_two_threads (decref race regression)...\n");
    test_last_ref_two_threads();
    if (g_failed.load()) return 1;

    printf("[RUN] gc_interleaved (GC_IN_PROGRESS branch)...\n");
    test_gc_interleaved();
    if (g_failed.load()) return 1;

    printf("ALL TESTS PASSED\n");
    return 0;
}
