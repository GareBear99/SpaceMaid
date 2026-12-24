#pragma once
#include <atomic>
#include <array>
#include <cstddef>
#include <cstdint>

// Lock-free single-producer / single-consumer communication between the
// audio thread (producer) and the editor thread (consumer), in the same
// spirit as FreeEQ8's SPSC design: the audio thread never locks, never
// allocates, and never waits for the UI. If the UI falls behind, display
// data is dropped or overwritten — audio is never delayed for graphics.

namespace spacemaid
{

//==============================================================================
// Triple-buffered atomic snapshot.
//
// Three slots rotate between writer, published, and reader. The writer
// (audio thread) fills its private slot, then atomically exchanges it with
// the published slot and marks it fresh. The reader (editor) atomically
// swaps its stale slot for the published one only when fresh data exists.
// Writer and reader therefore never touch the same slot, the reader always
// sees one coherent frame (never a torn mix of two blocks), and neither
// side ever blocks. This replaces four independent relaxed atomics, where
// the editor could read gain reduction from block N alongside input/output
// levels from block N+1.
template <typename T>
class TripleBuffer
{
public:
    TripleBuffer() = default;
    TripleBuffer (const TripleBuffer&) = delete;
    TripleBuffer& operator= (const TripleBuffer&) = delete;

    // Audio thread only. Fill the returned slot, then call publish().
    T& writeSlot() noexcept { return slots[(size_t) writeIndex]; }

    void publish() noexcept
    {
        const int old = middle.exchange (writeIndex | freshBit,
                                         std::memory_order_acq_rel);
        writeIndex = old & indexMask;
    }

    // Editor thread only. Returns true and copies the newest coherent
    // frame into `out` if one was published since the last acquire.
    bool acquire (T& out) noexcept
    {
        int cur = middle.load (std::memory_order_acquire);
        while ((cur & freshBit) != 0)
        {
            if (middle.compare_exchange_weak (cur, readIndex,
                                              std::memory_order_acq_rel,
                                              std::memory_order_acquire))
            {
                readIndex = cur & indexMask;
                out = slots[(size_t) readIndex];
                return true;
            }
        }
        return false;
    }

private:
    static constexpr int indexMask = 3;
    static constexpr int freshBit = 4;

    std::array<T, 3> slots {};
    std::atomic<int> middle { 1 }; // published slot index (+ freshBit)
    int writeIndex = 0;            // owned by the writer thread
    int readIndex = 2;             // owned by the reader thread
};

//==============================================================================
// Bounded lock-free SPSC ring buffer.
//
// One producer (audio thread) pushes, one consumer (editor) pops. Head and
// tail live on separate cache lines so the two threads do not false-share.
// A full ring drops the new item instead of blocking: display history may
// lose a sample, audio may never wait.
template <typename T, size_t Capacity>
class SpscRing
{
    static_assert ((Capacity & (Capacity - 1)) == 0, "Capacity must be a power of two");

public:
    SpscRing() = default;
    SpscRing (const SpscRing&) = delete;
    SpscRing& operator= (const SpscRing&) = delete;

    // Producer thread only. Returns false (item dropped) when full.
    bool push (const T& item) noexcept
    {
        const auto head = headPos.load (std::memory_order_relaxed);
        const auto next = head + 1;
        if (next - tailPos.load (std::memory_order_acquire) > Capacity)
            return false;
        buffer[head & mask] = item;
        headPos.store (next, std::memory_order_release);
        return true;
    }

    // Consumer thread only. Returns false when empty.
    bool pop (T& item) noexcept
    {
        const auto tail = tailPos.load (std::memory_order_relaxed);
        if (tail == headPos.load (std::memory_order_acquire))
            return false;
        item = buffer[tail & mask];
        tailPos.store (tail + 1, std::memory_order_release);
        return true;
    }

private:
    static constexpr size_t mask = Capacity - 1;

    std::array<T, Capacity> buffer {};
    alignas (64) std::atomic<size_t> headPos { 0 }; // written by producer
    alignas (64) std::atomic<size_t> tailPos { 0 }; // written by consumer
};

} // namespace spacemaid
