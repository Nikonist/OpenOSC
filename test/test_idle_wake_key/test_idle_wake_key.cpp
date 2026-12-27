// The key that wakes the backlight (GitHub #388), from the 1 ms samples to the events the controller handles.
// - A dark screen: any key only wakes it, as before.
// - A dimmed one: MENU only wakes it, whenever the controller looks: during the stroke, in a bounce of its press,
//   or after a tap that began and ended while the controller was busy. Its release and its hold give nothing.
// - Every other key gives there exactly the events it gives on a bright screen, also together with MENU.
// - Awake, or with an idle level that does not darken the screen, MENU acts.
#include "openosc/input/key_input.hpp"
#include "openosc/platform/idle_policy.hpp"
#include <cstdio>
#include <functional>
#include <memory>
#include <unity.h>
#include <vector>

using namespace openosc;

void setUp() {}
void tearDown() {}

namespace {
using Keys = std::function<uint32_t(uint32_t)>; // The keys down at a millisecond of the scene.
constexpr uint32_t Menu = Keypad::Menu, Timeout = 30000;
constexpr uint32_t Others[] = {Keypad::F1, Keypad::F2, Keypad::F3, Keypad::F4, Keypad::Up, Keypad::Down, Keypad::Left,
                               Keypad::Right, Keypad::Mode, Keypad::HoldSave, Keypad::AutoRange, Keypad::Relative};
Keys held(uint32_t key, uint32_t from, uint32_t to) { return [=](uint32_t ms) { return ms >= from && ms < to ? key : 0u; }; }
Keys both(Keys a, Keys b) { return [=](uint32_t ms) { return a(ms) | b(ms); }; }
IdleSettings idle(uint32_t level) {
    IdleSettings settings;
    settings.backlightSeconds = Timeout / 1000;
    settings.dimPercent = level;
    return settings;
}
bool same(const KeyEvents &a, const KeyEvents &b) {
    return a.shortPress == b.shortPress && a.longPress == b.longPress && a.repeat == b.repeat && a.press == b.press &&
           a.release == b.release && a.releaseLate == b.releaseLate && a.holdRepeat == b.holdRepeat;
}
struct Seen {
    std::vector<TimedKeyEvents> events;
    bool dimmed = false;
    unsigned wakes = 0;
};
// The screen idles at `settings` for its timeout, then the scene's keys are sampled each millisecond and the controller
// passes at `firstPass` and every `period` after it, as ApplicationController::run does.
struct Bench {
    IdleSettings settings;
    uint32_t brightness = 65, base = 0;
    std::unique_ptr<KeyInput> input = std::make_unique<KeyInput>();
    IdlePolicy policy;
    bool dimmed = false;
    explicit Bench(const IdleSettings &s, uint32_t start = 1000) : settings(s), base(start + Timeout) {
        input->reset(0, start);
        policy.configure(settings, start);
        dimmed = policy.poll(base, false).dimmed;
    }
    void idleAgain() {
        base += Timeout;
        dimmed = policy.poll(base, false).dimmed;
        TEST_ASSERT_TRUE(dimmed);
    }
    void pass(uint32_t now, uint32_t down, Seen &seen) {
        const uint32_t keys = input->activity() | input->keys();
        const uint32_t taken = settings.wakeTakes(dimmed, brightness, keys);
        if (keys) policy.activity(now);
        dimmed = policy.poll(now, false).dimmed;
        if (taken) { input->wake(down, now, taken); ++seen.wakes; }
        TimedKeyEvents event;
        while (input->take(event)) {
            event.at -= base;
            seen.events.push_back(event);
        }
    }
    Seen play(const Keys &keys, uint32_t length, uint32_t firstPass = 1, uint32_t period = 1) {
        Seen seen;
        for (uint32_t ms = 1; ms <= length; ++ms) {
            input->sample(keys(ms), base + ms);
            if (ms >= firstPass && (ms - firstPass) % period == 0) pass(base + ms, keys(ms), seen);
        }
        pass(base + length, keys(length), seen);
        seen.dimmed = dimmed;
        base += length;
        return seen;
    }
};
// What the keys give without any wake.
std::vector<TimedKeyEvents> plain(const Keys &keys, uint32_t length) {
    Bench bench(IdleSettings{});
    return bench.play(keys, length).events;
}
void sameEvents(const std::vector<TimedKeyEvents> &expected, const std::vector<TimedKeyEvents> &events, const char *what) {
    TEST_ASSERT_EQUAL_UINT_MESSAGE(expected.size(), events.size(), what);
    for (size_t i = 0; i < events.size(); ++i) {
        TEST_ASSERT_EQUAL_UINT32_MESSAGE(expected[i].at, events[i].at, what);
        TEST_ASSERT_TRUE_MESSAGE(same(expected[i].events, events[i].events), what);
    }
}
void tapped(uint32_t key, const Seen &seen) {
    TEST_ASSERT_EQUAL_UINT(1, seen.events.size());
    TEST_ASSERT_EQUAL_HEX32(key, seen.events[0].events.shortPress);
}
} // namespace

void test_the_level_decides() {
    IdleSettings settings = idle(0);
    for (const uint32_t key : Others) TEST_ASSERT_EQUAL_HEX32(Keypad::All, settings.wakeTakes(true, 65, key)); // Dark.
    TEST_ASSERT_EQUAL_HEX32(Keypad::All, settings.wakeTakes(true, 65, Menu));
    for (const uint32_t level : {5u, 10u, 15u, 20u, 25u}) {
        settings = idle(level);
        for (const uint32_t key : Others) {
            TEST_ASSERT_EQUAL_HEX32(0, settings.wakeTakes(true, 65, key));
            TEST_ASSERT_EQUAL_HEX32(Menu, settings.wakeTakes(true, 65, key | Menu)); // MENU alone of the two.
        }
        TEST_ASSERT_EQUAL_HEX32(0, settings.wakeTakes(false, 65, Menu)); // Awake.
        TEST_ASSERT_EQUAL_HEX32(0, settings.wakeTakes(true, 65, 0));     // No key.
        // The working brightness changed meanwhile: what counts is whether the idle level is below it now.
        TEST_ASSERT_EQUAL_HEX32(Menu, settings.wakeTakes(true, level + 1, Menu));
        TEST_ASSERT_EQUAL_HEX32(0, settings.wakeTakes(true, level, Menu));
        TEST_ASSERT_EQUAL_HEX32(0, settings.wakeTakes(true, level - 1, Menu));
        TEST_ASSERT_EQUAL_HEX32(Keypad::All, settings.wakeTakes(true, 0, Menu)); // A dark working level stays dark.
    }
}

// Every offset of the controller's pass against a tap, from its first millisecond to long after its release.
void test_menu_only_wakes_whenever_the_controller_looks() {
    for (const uint32_t length : {26u, 60u, 400u})
        for (uint32_t first = 10; first < 10 + length + 80; ++first)
            for (const uint32_t period : {1u, 7u, 1000u}) {
                Bench bench(idle(10));
                TEST_ASSERT_TRUE(bench.dimmed);
                const auto seen = bench.play(held(Menu, 10, 10 + length), 1000, first, period);
                char what[64];
                std::snprintf(what, sizeof what, "tap %u, pass at %u, then each %u ms", unsigned(length), unsigned(first), unsigned(period));
                TEST_ASSERT_EQUAL_UINT_MESSAGE(0, seen.events.size(), what);
                TEST_ASSERT_EQUAL_UINT_MESSAGE(1, seen.wakes, what);
                TEST_ASSERT_FALSE_MESSAGE(seen.dimmed, what);
                tapped(Menu, bench.play(held(Menu, 10, 110), 300)); // The next tap opens the menu.
            }
}

void test_a_bounce_starts_no_new_stroke() {
    // 1 ms contacts and gaps for the first 8 ms of the press and of the release.
    const Keys bouncing = [](uint32_t ms) { return (ms >= 10 && ms < 18) || (ms >= 200 && ms < 208) ? (ms & 1 ? 0u : Menu) : held(Menu, 10, 200)(ms); };
    for (uint32_t first = 10; first < 260; ++first) {
        Bench bench(idle(10));
        TEST_ASSERT_EQUAL_UINT(0, bench.play(bouncing, 600, first).events.size());
        tapped(Menu, bench.play(bouncing, 600));
    }
}

// A second MENU press around the wake, for every offset of the controller's pass from the first press to past the second.
// It counts when it began after the wake and the ordinary debounce tells it from the first one, whose release may be
// long confirmed by then, not yet confirmed, or still bouncing. Begun under the dimmed screen, it goes with the first.
void test_the_next_press_counts() {
    constexpr uint32_t Debounce = KeyGestures::DebounceMs, Up = 70, Length = 300;
    const auto contact = [](uint32_t from, uint32_t to, bool bouncing) -> Keys { // 1 ms gaps in its first and last 8 ms.
        return [=](uint32_t ms) {
            const bool gap = bouncing && ((ms - from) % 2 == 1) && (ms < from + 8 || ms + 8 > to);
            return ms >= from && ms < to && !gap ? Menu : 0u;
        };
    };
    unsigned counted = 0;
    for (const bool firstBounces : {false, true})
        for (const bool secondBounces : {false, true})
            for (const uint32_t gap : {1u, 5u, Debounce - 1, Debounce, Debounce + 1, Debounce + 2, 40u, 110u}) {
                const uint32_t again = Up + gap;
                const uint32_t start = firstBounces == secondBounces ? 1000 : uint32_t(0) - Timeout - 100; // Across the clock's wrap too.
                const auto keys = both(contact(11, Up, firstBounces), contact(again, again + 61, secondBounces));
                const auto strokes = plain(keys, Length); // Two, or one with a bounce in it.
                TEST_ASSERT_EQUAL_UINT(gap > Debounce ? 2 : 1, strokes.size());
                const std::vector<TimedKeyEvents> second(strokes.begin() + 1, strokes.end());
                for (uint32_t first = 11; first < again + 120; ++first)
                    for (const uint32_t period : {1u, 1000u}) {
                        Bench bench(idle(10), start);
                        const auto seen = bench.play(keys, Length, first, period);
                        char what[96];
                        std::snprintf(what, sizeof what, "pressed again after %u ms, pass %d ms after the release, bounces %d %d",
                                      unsigned(gap), int(first) - int(Up), firstBounces, secondBounces);
                        if (!second.empty() && first < again) {
                            sameEvents(second, seen.events, what);
                            ++counted;
                        } else TEST_ASSERT_EQUAL_UINT_MESSAGE(0, seen.events.size(), what);
                    }
            }
    TEST_ASSERT_GREATER_THAN_UINT(1000, counted);
}

// The wake reads the keys itself, up to a tick after their last sample.
void test_the_wake_between_two_samples() {
    constexpr uint32_t Debounce = KeyGestures::DebounceMs, Up = 100;
    struct Case { uint32_t sampledTo, wakeAt; bool down; uint32_t from, to, next; };
    constexpr Case cases[] = {
        {250, 251, true, 251, 400, 450},                            // Pressed again since the last sample.
        {Up - 1, Up, false, 0, 0, Up + Debounce + 1},               // Released since the last sample.
        {Up + Debounce - 1, Up + Debounce, false, 0, 0, Up + 60},   // Its release debounced by now, not yet sampled.
    };
    TimedKeyEvents event;
    for (const auto &c : cases) {
        KeyInput input;
        input.reset(0, 0);
        const auto run = [&](uint32_t from, uint32_t to, const Keys &keys) { for (uint32_t ms = from; ms <= to; ++ms) input.sample(keys(ms), ms); };
        run(1, c.sampledTo, held(Menu, 10, Up));
        input.wake(c.down ? Menu : 0, c.wakeAt, Menu);
        run(c.wakeAt + 1, c.next + 200, both(held(Menu, c.from, c.to), held(Menu, c.next, c.next + 100)));
        TEST_ASSERT_TRUE(input.take(event));
        TEST_ASSERT_EQUAL_HEX32(Menu, event.events.shortPress);
        TEST_ASSERT_EQUAL_UINT32(c.next + 100 + Debounce, event.at); // The next press alone.
        TEST_ASSERT_FALSE(input.take(event));
    }
    // A contact too short for a press, and the key back exactly at the end of the debounce: still one stroke.
    KeyInput input;
    input.reset(0, 0);
    const Keys contacts = both(held(Menu, 10, 15), held(Menu, 15 + Debounce, 200));
    for (uint32_t ms = 1; ms <= 300; ++ms) {
        input.sample(contacts(ms), ms);
        if (ms == 15 + Debounce - 1) input.wake(0, ms, Menu);
    }
    TEST_ASSERT_FALSE(input.take(event));
}

void test_a_hold_only_wakes() {
    for (const uint32_t first : {10u, 30u, 500u, 1100u, 2600u}) { // 1100: the hold's own event waits in the queue.
        Bench bench(idle(10));
        TEST_ASSERT_EQUAL_UINT(0, bench.play(held(Menu, 10, 2500), 3000, first).events.size());
        const auto next = bench.play(held(Menu, 10, 1500), 2000); // Settings, with the hold after it.
        TEST_ASSERT_EQUAL_UINT(1, next.events.size());
        TEST_ASSERT_EQUAL_HEX32(Menu, next.events[0].events.longPress);
    }
}

void test_other_keys_act_as_on_a_bright_screen() {
    for (const uint32_t key : Others)
        for (const uint32_t length : {60u, 700u, 2600u}) {
            const auto keys = held(key, 10, 10 + length);
            const auto expected = plain(keys, 3000);
            for (const uint32_t first : {10u, 11u, 40u, 100u, 2900u}) {
                Bench bench(idle(10));
                const auto seen = bench.play(keys, 3000, first);
                sameEvents(expected, seen.events, "another key alone");
                TEST_ASSERT_TRUE(!seen.wakes && !seen.dimmed);
            }
        }
}

// MENU before, with and after another key, all under the dimmed screen: that key's events stay, with their times.
void test_menu_with_another_key() {
    const uint32_t chord = Keypad::HoldSave | Keypad::Mode;
    for (const uint32_t key : {Keypad::F1, Keypad::Right, Keypad::HoldSave, Keypad::AutoRange, Keypad::Relative})
        for (const uint32_t length : {90u, 2600u})
            for (const uint32_t menu : {10u, 50u, 95u, 300u}) {
                const auto other = held(key, 50, 50 + length);
                const auto keys = both(other, held(Menu, menu, menu + 80));
                Bench bench(idle(10));
                sameEvents(plain(other, 3000), bench.play(keys, 3000, 420).events, "a key with MENU");
            }
    const auto pair = held(chord, 50, 400);
    Bench bench(idle(10));
    const auto seen = bench.play(both(pair, held(Menu, 60, 390)), 1000, 200);
    sameEvents(plain(pair, 1000), seen.events, "HOLD + MODE with MENU");
    TEST_ASSERT_EQUAL_HEX32(KeyEvents::HoldMode, seen.events[0].events.shortPress);
    // The controller looks between the two: the first key wakes, and what follows is on a bright screen.
    Bench first(idle(10));
    const auto after = first.play(both(held(Keypad::F1, 10, 300), held(Menu, 100, 200)), 1000);
    TEST_ASSERT_EQUAL_UINT(2, after.events.size());
    TEST_ASSERT_EQUAL_HEX32(Menu, after.events[0].events.shortPress);
    TEST_ASSERT_EQUAL_HEX32(Keypad::F1, after.events[1].events.shortPress);
}

void test_a_dark_screen_takes_any_key() {
    for (const uint32_t first : {10u, 100u, 600u}) { // During the stroke, and after it.
        for (const uint32_t key : Others) {
            Bench bench(idle(0));
            const auto seen = bench.play(held(key, 10, 500), 1000, first);
            TEST_ASSERT_TRUE(seen.events.empty() && seen.wakes == 1 && !seen.dimmed);
        }
        Bench bench(idle(0));
        TEST_ASSERT_EQUAL_UINT(0, bench.play(held(Menu, 10, 500), 1000, first).events.size());
        tapped(Menu, bench.play(held(Menu, 10, 110), 300));
    }
    Bench pair(idle(0)); // With MENU: every stroke, as before.
    TEST_ASSERT_EQUAL_UINT(0, pair.play(both(held(Keypad::F1, 10, 300), held(Menu, 12, 200)), 1000, 20).events.size());
    Bench power(idle(0)); // REL/Power still counts towards power off, from the wake at 10 ms.
    const auto off = power.play(held(Keypad::Relative, 10, 3000), 3500, 10);
    TEST_ASSERT_EQUAL_UINT(1, off.events.size());
    TEST_ASSERT_EQUAL_HEX32(Keypad::Relative, off.events[0].events.longPress);
    TEST_ASSERT_EQUAL_UINT32(10 + KeyGestures::LongHoldMs, off.events[0].at);
}

void test_menu_acts_on_a_screen_that_is_not_darker() {
    Bench bright(idle(25));
    bright.brightness = 25; // Idle at its working brightness.
    TEST_ASSERT_TRUE(bright.dimmed);
    tapped(Menu, bright.play(held(Menu, 10, 110), 300));
    Bench awake(idle(10));
    TEST_ASSERT_EQUAL_UINT(0, awake.play(held(Menu, 10, 110), 300).events.size());
    tapped(Menu, awake.play(held(Menu, 10, 110), 300)); // Awake since the tap before.
    awake.idleAgain();
    awake.brightness = 5; // Turned down meanwhile, below the idle level.
    tapped(Menu, awake.play(held(Menu, 10, 110), 300));
}

// Presses and releases both count as activity, once, also those between two looks of the controller.
void test_the_changed_keys_are_reported() {
    KeyInput input;
    input.reset(0, 0);
    input.sample(Menu, 1);
    input.sample(Menu, 2);
    TEST_ASSERT_EQUAL_HEX32(Menu, input.activity());
    TEST_ASSERT_EQUAL_HEX32(0, input.activity()); // Held: keys() has it.
    TEST_ASSERT_EQUAL_HEX32(Menu, input.keys());
    input.sample(0, 3);
    TEST_ASSERT_EQUAL_HEX32(Menu, input.activity());
    input.sample(Keypad::Relative, 4);
    input.sample(Keypad::F1, 5);
    input.sample(0, 6);
    TEST_ASSERT_EQUAL_HEX32(Keypad::Relative | Keypad::F1, input.activity());
}

// The queue closes up over MENU's events, across the wrap of its index and of the millisecond clock.
void test_the_queue_keeps_the_rest_in_order() {
    const Keys taps = [](uint32_t ms) { // F1, MENU, F2, MENU, F3... every 100 ms.
        constexpr uint32_t order[] = {Keypad::F1, Menu, Keypad::F2, Menu, Keypad::F3, Menu, Keypad::F4, Menu};
        return ms % 100 >= 10 && ms % 100 < 60 && ms / 100 < 8 ? order[ms / 100] : 0u;
    };
    const Keys others = [&](uint32_t ms) { return taps(ms) & ~Menu; };
    const auto expected = plain(others, 1000);
    TEST_ASSERT_EQUAL_UINT(4, expected.size());
    constexpr uint32_t Before = KeyInput::Capacity - 3; // Events that bring the index near the end of the queue.
    for (const uint32_t start : {1000u, uint32_t(0) - 2 * Timeout - Before * 100 - 350}) {
        Bench bench(idle(10), start);
        const Keys rights = [](uint32_t ms) { return ms % 100 < 50 ? uint32_t(Keypad::Right) : 0u; };
        TEST_ASSERT_EQUAL_UINT(Before, bench.play(rights, Before * 100 - 1).events.size());
        bench.idleAgain();
        sameEvents(expected, bench.play(taps, 1000, 950).events, "taps in the queue");
        tapped(Menu, bench.play(held(Menu, 10, 110), 300));
    }
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_the_level_decides);
    RUN_TEST(test_menu_only_wakes_whenever_the_controller_looks);
    RUN_TEST(test_a_bounce_starts_no_new_stroke);
    RUN_TEST(test_the_next_press_counts);
    RUN_TEST(test_the_wake_between_two_samples);
    RUN_TEST(test_a_hold_only_wakes);
    RUN_TEST(test_other_keys_act_as_on_a_bright_screen);
    RUN_TEST(test_menu_with_another_key);
    RUN_TEST(test_a_dark_screen_takes_any_key);
    RUN_TEST(test_menu_acts_on_a_screen_that_is_not_darker);
    RUN_TEST(test_the_changed_keys_are_reported);
    RUN_TEST(test_the_queue_keeps_the_rest_in_order);
    return UNITY_END();
}
