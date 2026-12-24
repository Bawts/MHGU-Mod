#include <stdint.h>

// A full turn is 65536. Follow the camera-relative GU target along the short arc.
// Integrate in simulation ticks so a 30 fps update follows the same path as two 60 fps ticks.
static uint16_t steer(uint16_t heading, uint16_t target, float ticks)
{
    for (unsigned i = 0; i < 8 && ticks > 0.f; ++i, ticks -= 1.f) {
        int error = (int16_t)(target - heading);
        if (!error) break;
        if (error == -32768 && target > heading) error = 32768;
        int gap = error < 0 ? -error : error;
        // Small corrections track mouse movement closely. Large WASD changes
        // are capped at 10 degrees per tick and ease out over the last 20.
        int speed = gap > 3640 ? 1820 : (gap + 1) / 2;
        int delta = ticks >= 1.f ? speed : (int)(speed * ticks + .5f);
        if (delta < 1) delta = 1;
        heading += error < 0 ? -delta : delta;
    }
    return heading;
}
