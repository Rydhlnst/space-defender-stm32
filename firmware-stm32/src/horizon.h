// Pemandangan disintesis hanya untuk piksel latar yang dikirim ke TFT.
// Setiap sektor punya palet langit sendiri. Koordinat tetap selama satu transfer.
#pragma once

typedef struct {
    uint16_t sky[9];
    uint16_t sun, rim, glint, far_peak, near_peak, water;
} landscape_t;

#define TINT(hex) RGB(((hex) >> 16) & 255, ((hex) >> 8) & 255, (hex) & 255)
static const landscape_t landscapes[] = {
    { { TINT(0x080b27), TINT(0x11123b), TINT(0x21184f), TINT(0x43236c),
        TINT(0x783375), TINT(0xb84a75), TINT(0xfe8457), TINT(0xffbd71), TINT(0xffdfa0) },
      TINT(0xffed9b), TINT(0xff814c), TINT(0xffaf74), TINT(0x673278), TINT(0x281d50), TINT(0x27193e) },
    { { TINT(0x050b22), TINT(0x0a1332), TINT(0x102048), TINT(0x163259),
        TINT(0x154e73), TINT(0x177a88), TINT(0x39b8ae), TINT(0x84e6c6), TINT(0xd0ffe0) },
      TINT(0xd1ffe8), TINT(0x4cd6cc), TINT(0x78fbe0), TINT(0x186384), TINT(0x15355a), TINT(0x102944) },
    { { TINT(0x090822), TINT(0x150e36), TINT(0x251147), TINT(0x38105e),
        TINT(0x691c8c), TINT(0xa33bad), TINT(0xe955a9), TINT(0xff98d1), TINT(0xffb1d9) },
      TINT(0xf8c9ff), TINT(0xaf55f8), TINT(0xf5a4ef), TINT(0x682775), TINT(0x301342), TINT(0x201235) }
};
#undef TINT

static uint16_t Blend565(uint16_t a, uint16_t b, int n) {
    int r = ((a >> 11) * (16 - n) + (b >> 11) * n) >> 4;
    int g = (((a >> 5) & 63) * (16 - n) + ((b >> 5) & 63) * n) >> 4;
    int blue = ((a & 31) * (16 - n) + (b & 31) * n) >> 4;
    return (uint16_t)((r << 11) | (g << 5) | blue);
}

static int Ridge(int x, const uint8_t *peaks) {
    int segment = x >> 3;
    int mix = x & 7;
    return (peaks[segment] * (8 - mix) + peaks[segment + 1] * mix) / 8
           + ((x * 29 + x / 3) % 3);
}

static uint16_t Horizon(int x, int y, int scene_id) {
    static const uint8_t far[] = { 9,14,8,17,12,8,4,9,4,2,1,2,4,5,9,7,10,15,11,19,12 };
    static const uint8_t near[] = { 12,6,10,5,7,4,2,1,0,0,0,0,0,1,2,5,4,7,4,6,12 };
    int title = scene_id == 0;
    int sector = title ? 0 : scene_id - 1;
    const landscape_t *land = &landscapes[sector];
    int horizon = title ? 78 : 101;
    int sun_x = title ? 80 : 119 - sector * 36;
    int sun_y = title ? 68 : 83;
    int dx = x - sun_x, dy = y - sun_y;
    int radius = title ? 24 : 17;
    uint32_t noise = (uint32_t)(y * 7823 + x * 3413 + x * y * 73);
    noise ^= noise >> 7;
    if (y >= horizon) {
        int depth = y - horizon;
        int ripple = (y * 17 + (y >> 2)) % 11 - 5;
        int distance = dx + ripple;
        int width = radius - depth / 2;
        int reflection = distance > -width && distance < width;
        if (depth < 12 && ((x + ripple) / 9 + 2 * y) % 5 == 0)
            return Blend565(land->water, land->glint, reflection ? 10 : 3);
        if (reflection && depth < 11 && y % 3 != 1)
            return Blend565(land->water, land->rim, 14 - depth);
        return Blend565(land->water, land->sky[0], depth < 14 ? depth : 15);
    }
    if (y + 23 >= horizon) {
        int hill = horizon - Ridge(x, near);
        if (y >= hill) return land->near_peak;
        int ridge = horizon - Ridge(x, far);
        if (y >= ridge) {
            if (y == ridge && x % 8 < 4) return land->rim;
            return land->far_peak;
        }
    }
    int gradient = y * 124 / horizon;
    int i = gradient / 16;
    uint16_t sky = Blend565(land->sky[i], land->sky[i + 1], gradient & 15);
    int distance2 = dx * dx + dy * dy;
    if (distance2 < radius * radius) {
        if (sector == 2 && (dx + 3) * (dx + 3) + (dy + 2) * (dy + 2) < 225)
            return land->sky[1];
        if (dy < 1 || dy % 4 != 1)
            return Blend565(land->sun, land->rim, (dy + radius) * 8 / radius);
    }
    if (sector == 1 && dx > -32 && dx < 32 && dy + dx / 4 == 3) return land->glint;
    if (y < horizon - 19 && noise % 151 == 0) return land->glint;
    if (y > horizon / 2 && (y * 23) % 17 < 3 && ((x + 4 * y) % 64) < 21)
        sky = Blend565(sky, land->glint, 3);
    if (!title) sky = Blend565(sky, land->sky[0], 5);
    return sky;
}
