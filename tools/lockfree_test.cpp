// SpaceMaid lock-free transport test: TripleBuffer (audio -> editor
// visual frames) and SpscRing (editor -> audio events).
// Build: g++ -std=c++17 -O2 -pthread tools/lockfree_test.cpp -o /tmp/lockfree_test
#include "../SpaceMaidJUCE/Source/LockFree.h"
#include <cstdio>
#include <thread>
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)
struct Frame { std::uint64_t seq = 0; float a = 0, b = 0, c = 0; };
int main()
{
    // TripleBuffer: no frame before publish; coherent frame after.
    spacemaid::TripleBuffer<Frame> tb;
    Frame out;
    CHECK(! tb.acquire(out));
    auto& w = tb.writeSlot(); w = { 1, 1.f, 1.f, 1.f }; tb.publish();
    CHECK(tb.acquire(out) && out.seq == 1 && out.a == 1.f);
    CHECK(! tb.acquire(out)); // nothing fresh
    // Writer laps reader: newest coherent frame wins, never torn.
    for (std::uint64_t i = 2; i <= 100; ++i)
    { auto& s = tb.writeSlot(); s = { i, (float) i, (float) i, (float) i }; tb.publish(); }
    CHECK(tb.acquire(out) && out.seq == 100 && out.a == 100.f && out.b == 100.f && out.c == 100.f);

    // SpscRing: order, wrap, full-drop, empty.
    spacemaid::SpscRing<int, 8> ring;
    int v = -1;
    CHECK(! ring.pop(v));
    for (int i = 0; i < 8; ++i) CHECK(ring.push(i));
    CHECK(! ring.push(99)); // full: dropped, never blocks
    for (int i = 0; i < 8; ++i) { CHECK(ring.pop(v)); CHECK(v == i); }
    CHECK(! ring.pop(v));
    for (int round = 0; round < 1000; ++round) // wraparound
    { CHECK(ring.push(round)); CHECK(ring.pop(v)); CHECK(v == round); }

    // Two-thread stress: every value arrives exactly once, in order;
    // triple-buffer frames are never torn (a==b==c==seq).
    spacemaid::SpscRing<std::uint64_t, 1024> q;
    spacemaid::TripleBuffer<Frame> tb2;
    constexpr std::uint64_t N = 2000000;
    std::thread producer([&] {
        for (std::uint64_t i = 0; i < N; ++i)
        {
            while (! q.push(i)) std::this_thread::yield();
            auto& s = tb2.writeSlot();
            s = { i, (float) (i & 0xffff), (float) (i & 0xffff), (float) (i & 0xffff) };
            tb2.publish();
        }
    });
    std::uint64_t expect = 0; Frame f; long torn = 0, frames = 0;
    while (expect < N)
    {
        std::uint64_t got;
        if (q.pop(got)) { CHECK(got == expect); ++expect; }
        if (tb2.acquire(f)) { ++frames; if (! (f.a == f.b && f.b == f.c)) ++torn; }
    }
    producer.join();
    CHECK(torn == 0);
    std::printf("lockfree_test: %s (frames seen %ld, torn %ld)\n",
                fails == 0 ? "PASS" : "FAIL", frames, torn);
    return fails == 0 ? 0 : 1;
}
