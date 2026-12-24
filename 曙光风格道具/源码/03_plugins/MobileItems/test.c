#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include "src/steering.h"
#include "src/native_items.h"

static int distance_to(uint16_t a, uint16_t b) { return abs((int16_t)(a-b)); }

int main(void) {
    for (unsigned dest = 0; dest < 65536; dest++) {
        uint16_t a = 65501, b = a;
        assert(steer(a, dest, 0) == a);
        for (int i = 0; i < 40; ++i) {
            uint16_t next = steer(a, dest, 1);
            assert(distance_to(next,a) <= 1820);
            assert(a == dest || distance_to(next,dest) < distance_to(a,dest));
            a = next;
            if (i % 2) {
                b = steer(b,dest,2);
                assert(a == b);
            }
        }
        assert(a == dest);
    }
    uint16_t a = 0;
    for (int i = 0; i < 12; ++i) {
        a = steer(a,16384,1);
        assert(a % 8192 != 0);
    }
    assert(distance_to(a,16384) < 182);
    for (int i = 0; i < 720; ++i) {
        uint16_t target = 16384 + i * 182;
        a = steer(a,target,1);
        assert(distance_to(a,target) <= 182);
    }
    assert(steer(65535,1,1) == 0);
    assert(mobile_native_item(86,50) && mobile_native_item(87,360));
    assert(mobile_native_item(15,71) && mobile_native_item(16,76));
    assert(!mobile_native_item(87,10) && !mobile_native_item(15,89));
    assert(!mobile_native_item(90,56) && !mobile_native_item(0,50));
    puts("PASS: 65536 headings, 30/60 step equivalence, 90 degree turn, moving camera, action guards");
}
