#pragma once
#include "openosc/input/gestures.hpp"
#include "openosc/platform/input.hpp"
#include <atomic>

namespace openosc {
struct TimedKeyEvents { KeyEvents events; uint32_t at=0; };
// One sampling producer and one foreground consumer. Stroke classification
// keeps its original time even when a Flash operation delays the consumer.
class KeyInput {
public:
    static constexpr uint32_t Capacity=128;
    using Queue = TimedKeyEvents[Capacity];
#ifdef OPENOSC_GD32H737
    explicit constexpr KeyInput(Queue& queue) : queue_(queue) {}
#endif
    void reset(uint32_t keys,uint32_t now) {
        gestures_=KeyGestures{}; gestures_.poll(keys,now);
        written_=read_=0; keys_=keys; activity_=0; dropped_=0; holding_=false;
    }
    // A wake takes the strokes of `taken` (IdleSettings::wakeTakes), finished ones not yet handled included.
    // All of them: everything starts over with the keys held, except that REL/Power still counts towards its
    // hold (power off from a dark screen); its short release gives nothing. Some: the other keys' events
    // and strokes stay as they are.
    void wake(uint32_t keys,uint32_t now,uint32_t taken=Keypad::All) {
        if (taken!=Keypad::All) { drop(taken); gestures_.take(taken,keys,now); return; }
        reset(keys,now); gestures_.holdOnly(Keypad::Relative,now);
    }
    void sample(uint32_t keys,uint32_t now) {
        if (const uint32_t changed=keys_.exchange(keys,std::memory_order_relaxed)^keys)
            activity_.fetch_or(KeyEvents::Mask(changed),std::memory_order_release);
        const auto events=gestures_.poll(keys,now);
        uint32_t held=0;
        const bool holding=gestures_.holding(Keypad::Relative,now,held);
        holdMs_.store(held,std::memory_order_relaxed); holding_.store(holding,std::memory_order_release);
        if (!events.any()) return;
        const uint32_t written=written_.load(std::memory_order_relaxed);
        if (uint32_t(written-read_.load(std::memory_order_acquire))==Capacity) {
            dropped_.fetch_add(1,std::memory_order_relaxed); return;
        }
        queue_[written&(Capacity-1)]={events,now};
        written_.store(written+1,std::memory_order_release);
    }
    bool take(TimedKeyEvents &event) {
        const uint32_t read=read_.load(std::memory_order_relaxed);
        if (read==written_.load(std::memory_order_acquire)) return false;
        event=queue_[read&(Capacity-1)]; read_.store(read+1,std::memory_order_release);
        return true;
    }
    bool pending() const { return read_.load(std::memory_order_acquire)!=written_.load(std::memory_order_acquire); } // Events not taken yet.
    uint32_t keys() const { return keys_.load(std::memory_order_acquire); }
    // REL/Power held towards power off: how long, as of the last sample.
    bool powerHold(uint32_t &elapsed) const {
        if (!holding_.load(std::memory_order_acquire)) return false;
        elapsed=holdMs_.load(std::memory_order_relaxed); return true;
    }
    // The keys pressed or released since the last call, also a stroke that began and ended in between.
    uint32_t activity() { return activity_.exchange(0,std::memory_order_acq_rel); }
    uint32_t dropped() { return dropped_.exchange(0,std::memory_order_acq_rel); }
private:
    // Removes the events of `keys` from the queue. The producer is stopped meanwhile (InputService::wake).
    void drop(uint32_t keys) {
        const uint32_t written=written_.load(std::memory_order_relaxed);
        uint32_t kept=read_.load(std::memory_order_relaxed);
        for (uint32_t i=kept;i!=written;++i) {
            TimedKeyEvents event=queue_[i&(Capacity-1)];
            event.events.drop(keys);
            if (event.events.any()) queue_[kept++&(Capacity-1)]=event;
        }
        written_.store(kept,std::memory_order_release);
    }
    KeyGestures gestures_;
#ifdef OPENOSC_GD32H737
    Queue& queue_;
#else
    Queue queue_;
#endif
    std::atomic<uint32_t> written_{0},read_{0},keys_{0},dropped_{0},holdMs_{0};
    std::atomic<KeyEvents::Mask> activity_{0};
    std::atomic<bool> holding_{false};
};
} // namespace openosc
