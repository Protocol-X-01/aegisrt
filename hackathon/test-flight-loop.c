/* Synthetic frame and fake capture-driver integration tests, no sensor needed. */
#include "capture-adapter.h"
#include "flight-loop.h"
#include <stdio.h>
#include <string.h>

#define W 64
#define H 64
static uint8_t image[W * H];
static uint16_t thermal[W * H];
static void *buffers[] = {image};
static int releases, acquired_index, release_fail;
static uint64_t now_ns = 1;
static int failures;
#define CHECK(c, msg) do { if (!(c)) { printf("FAIL: %s\n", msg); failures++; } } while (0)

static int fake_get(void *ctx, uint64_t timeout)
{ (void)ctx; (void)timeout; return acquired_index; }
static int fake_release(void *ctx, unsigned i)
{ (void)ctx; (void)i; releases++; return release_fail ? -1 : 0; }
static uint64_t fake_now(void) { return now_ns; }
static const aegis_capture_ops_t ops = {fake_get, fake_release, fake_now};

static void base_image(void)
{
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++)
            image[y * W + x] = (uint8_t)((x * 17 + y * 31 + x * y * 7) & 255);
}

int main(void)
{
    aegis_capture_adapter_t adapter;
    aegis_frame_source_t source;
    aegis_flight_state_t state;
    aegis_flight_result_t result;
    aegis_gyro_t still = {0, 0, 0, 1}, rolling = {0, 0, 0.4f, 1};
    int context = 1;
    base_image();
    aegis_flight_init(&state);
    CHECK(aegis_capture_attach(&adapter, &context, &ops, buffers, 1, sizeof(image),
                               W, H, W, AEGIS_FRAME_LUMA8, 1) == 0, "attach luma");
    aegis_capture_source(&adapter, &source);
    CHECK(aegis_flight_step(&state, &source, &still, &result) == 1 && result.motion_pixels == 0,
          "first frame seeds background");
    CHECK(releases == 1 && adapter.held_index == -1, "first frame released");
    now_ns++;
    for (int y = 20; y < 25; y++) for (int x = 20; x < 25; x++)
        image[y * W + x] = (uint8_t)(255 - image[y * W + x]);
    CHECK(aegis_flight_step(&state, &source, &still, &result) == 1 && result.motion_pixels > 0,
          "motion reported");
    now_ns++;
    CHECK(aegis_flight_step(&state, &source, &rolling, &result) == 1 && result.ego_enabled,
          "gyro Z activates auto compensation");
    now_ns++;
    CHECK(aegis_flight_step(&state, &source, &still, &result) == 1 && !result.ego_enabled,
          "gyro hysteresis turns off when still");
    memset(image, 100, sizeof(image));
    aegis_flight_init(&state);
    now_ns++;
    CHECK(aegis_flight_step(&state, &source, &still, &result) == 1, "seed flat frame");
    now_ns++;
    CHECK(aegis_flight_step(&state, &source, &rolling, &result) == 1 &&
          result.shift_x == 0 && result.shift_y == 0 && result.motion_pixels == 0,
          "flat frame does not invent a shift");
    int before = releases;
    CHECK(aegis_flight_step(&state, &source, &still, &result) == -1 && releases == before + 1,
          "duplicate timestamp rejected and frame released");
    acquired_index = -1;
    CHECK(aegis_flight_step(&state, &source, &still, &result) == 0, "timeout is not a frame");
    acquired_index = -2;
    CHECK(aegis_flight_step(&state, &source, &still, &result) == -1, "driver error reported");
    acquired_index = 4;
    before = releases;
    CHECK(aegis_flight_step(&state, &source, &still, &result) == -1 && releases == before + 1,
          "invalid driver index is released and reported");
    acquired_index = 0;
    now_ns++;
    release_fail = 1;
    CHECK(aegis_flight_step(&state, &source, &still, &result) == -1 && adapter.held_index == 0,
          "release failure retains ownership");
    release_fail = 0;
    CHECK(aegis_capture_close(&adapter) == 0, "failed release can be retried");

    void *thermal_buffers[] = {thermal};
    for (int i = 0; i < W * H; i++) thermal[i] = 1000;
    for (int y = 10; y < 15; y++) for (int x = 30; x < 35; x++) thermal[y * W + x] = 6000;
    CHECK(aegis_capture_attach(&adapter, &context, &ops, thermal_buffers, 1, sizeof(thermal),
                               W, H, W * 2, AEGIS_FRAME_THERMAL16, 1) == 0, "attach thermal");
    aegis_capture_source(&adapter, &source);
    now_ns++;
    CHECK(aegis_flight_step(&state, &source, NULL, &result) == 1 && result.thermal_count == 1,
          "raw thermal candidate propagated");
    CHECK(aegis_capture_close(&adapter) == 0, "close thermal adapter");
    CHECK(aegis_capture_attach(&adapter, &context, &ops, thermal_buffers, 1, 1,
                               W, H, W * 2, AEGIS_FRAME_THERMAL16, 1) == -1,
          "undersized capture buffer rejected");
    printf("flight loop and capture adapter: %s\n", failures ? "FAILED" : "ALL PASS");
    return failures ? 1 : 0;
}
