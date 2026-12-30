#include "../src/app/frame_pacer.hpp"

#include <doctest/doctest.h>

TEST_CASE("Frame pacer: loading stalls do not reappear after resetting history") {
    FramePacer pacer;
    pacer.step(76.5f);
    // The fourth sample still averages the initial load. After the outlier
    // reset, only the new samples may enter the mean. Previously a stale
    // 76.5 at index zero produced a false ~19.45 s step every fifth frame.
    for (int i = 0; i < 4; ++i) pacer.step(0.43f);
    for (int i = 0; i < 100; ++i) {
        CHECK(pacer.step(0.43f) == doctest::Approx(0.43f));
    }
}

TEST_CASE("Frame pacer: reset at any circular index refills from new samples") {
    for (int offset = 4; offset < 44; ++offset) {
        FramePacer pacer;
        for (int i = 0; i < offset; ++i) pacer.step(1.0f / 30.0f);
        CHECK(pacer.step(73.0f) == doctest::Approx(73.0f));
        for (int i = 0; i < 40; ++i) {
            CHECK(pacer.step(0.4f) == doctest::Approx(0.4f));
        }
    }
}
