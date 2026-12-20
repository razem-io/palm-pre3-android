// Turns what the sensor at the back of the Pre 3 counts into a picture. Every
// pixel sees only one colour, always four of them belong together:
//   green red
//   blue  green
#pragma once
#include <arm_neon.h>
#include <math.h>
#include <stdint.h>
#include <stdlib.h>

namespace raw {

constexpr int W = 1296, H = 972, LARGE_W = 2608, LARGE_H = 1960;
constexpr int BLACK = 10;  // what it counts without light, 42 of 1023
constexpr int WHITE = 255 - BLACK;

struct Colors {
    float red = 1.6f, blue = 1.6f;  // how much weaker the filters are than green
    int16_t m[3][3];  // The filters let through some of the other colours, this takes it away.
    uint8_t curve[1024];

    Colors() {
        for (int i = 0; i < 1024; i++) {
            const float x = i / (4.f * WHITE);
            curve[i] = x >= 1 ? 255 : lrintf(255 * (x < .018f ? 4.5f * x : 1.099f * powf(x, .45f) - .099f));
        }
        static const float mix[3][3] = {{1.6f, -.45f, -.15f}, {-.25f, 1.5f, -.25f}, {-.05f, -.55f, 1.6f}};
        for (int i = 0; i < 3; i++)
            for (int k = 0; k < 3; k++) m[i][k] = lrintf(mix[i][k] * 16384);
    }
    static int16x8_t even(uint8x8_t count, float by) {
        const int16x8_t v = vreinterpretq_s16_u16(vshll_n_u8(count, 5));
        return vminq_s16(vqrdmulhq_n_s16(v, lrintf(by * 8192)), vdupq_n_s16(8 * WHITE));
    }
    // n is a multiple of 8
    void line(const uint8_t *r, const uint8_t *g, const uint8_t *b, uint8_t *out, int n) const {
        const uint8x8_t black = vdup_n_u8(BLACK);
        for (int x = 0; x < n; x += 8, out += 32) {
            // Eight times the count. Red and blue must not get brighter than green
            // can be, otherwise all that is too bright turns pink.
            const int16x8_t v[3] = {even(vqsub_u8(vld1_u8(r + x), black), red),
                                    even(vqsub_u8(vld1_u8(g + x), black), 1),
                                    even(vqsub_u8(vld1_u8(b + x), black), blue)};
            uint16_t s[3][8];
            for (int i = 0; i < 3; i++) {
                int16x8_t a = vqrdmulhq_n_s16(v[0], m[i][0]);
                a = vqaddq_s16(a, vqrdmulhq_n_s16(v[1], m[i][1]));
                a = vqaddq_s16(a, vqrdmulhq_n_s16(v[2], m[i][2]));
                a = vminq_s16(vmaxq_s16(a, vdupq_n_s16(0)), vdupq_n_s16(1023));
                vst1q_u16(s[i], vreinterpretq_u16_s16(a));
            }
            for (int k = 0; k < 8; k++) {
                out[4 * k] = curve[s[0][k]];
                out[4 * k + 1] = curve[s[1][k]];
                out[4 * k + 2] = curve[s[2][k]];
                out[4 * k + 3] = 255;
            }
        }
    }
};

// One dot for every four pixels, 640x480 from the middle.
inline void preview(const Colors &c, const uint8_t *in, uint8_t *out) {
    uint8_t r[640], g[640], b[640];
    for (int y = 0; y < 480; y++, out += 640 * 4) {
        const uint8_t *p = in + (2 * y + 6) * W + 8, *q = p + W;
        for (int x = 0; x < 640; x += 16) {
            const uint8x16x2_t a = vld2q_u8(p + 2 * x), d = vld2q_u8(q + 2 * x);
            vst1q_u8(r + x, a.val[1]);
            vst1q_u8(g + x, vhaddq_u8(a.val[0], d.val[1]));
            vst1q_u8(b + x, d.val[0]);
        }
        c.line(r, g, b, out, 640);
    }
}

// Line y of the 2592x1944 pixels in the middle of the large picture. The
// missing colours come from the neighbours.
inline void large_line(const Colors &c, const uint8_t *in, int y, uint8_t *out) {
    constexpr int N = LARGE_W - 16;
    static thread_local uint8_t r[N], g[N], b[N];
    const uint8_t *p = in + (y + 8) * LARGE_W + 8, *u = p - LARGE_W, *d = p + LARGE_W;
    uint8_t *one = y & 1 ? b : r, *other = y & 1 ? r : b;  // the colour within this line
    const uint8x16_t green = vreinterpretq_u8_u16(vdupq_n_u16(y & 1 ? 0xff00 : 0x00ff));  // where it is in this line
    auto four = [](uint8x16_t a, uint8x16_t b, uint8x16_t c, uint8x16_t d) {
        const uint16x8_t l = vaddq_u16(vaddl_u8(vget_low_u8(a), vget_low_u8(b)), vaddl_u8(vget_low_u8(c), vget_low_u8(d)));
        const uint16x8_t h = vaddq_u16(vaddl_u8(vget_high_u8(a), vget_high_u8(b)), vaddl_u8(vget_high_u8(c), vget_high_u8(d)));
        return vcombine_u8(vrshrn_n_u16(l, 2), vrshrn_n_u16(h, 2));
    };
    for (int x = 0; x < N; x += 16) {
        const uint8x16_t here = vld1q_u8(p + x), left = vld1q_u8(p + x - 1), right = vld1q_u8(p + x + 1);
        const uint8x16_t up = vld1q_u8(u + x), down = vld1q_u8(d + x);
        const uint8x16_t across = vrhaddq_u8(left, right), along = vrhaddq_u8(up, down);
        const uint8x16_t corners = four(vld1q_u8(u + x - 1), vld1q_u8(u + x + 1), vld1q_u8(d + x - 1), vld1q_u8(d + x + 1));
        // Along an edge, not across it.
        const uint8x16_t h = vabdq_u8(left, right), v = vabdq_u8(up, down);
        const uint8x16_t between = vbslq_u8(vcltq_u8(h, v), across, vbslq_u8(vcltq_u8(v, h), along, four(left, right, up, down)));
        vst1q_u8(g + x, vbslq_u8(green, here, between));
        vst1q_u8(one + x, vbslq_u8(green, across, here));
        vst1q_u8(other + x, vbslq_u8(green, along, corners));
    }
    c.line(r, g, b, out, N);
}

// The sensor multiplies by two at two places; 32 means as it is.
inline int gain_code(int gain) {
    return gain >= 256 ? 0x180 | gain / 4 : gain >= 128 ? 0x080 | gain / 2 : gain;
}

struct Exposure {
    int lines = 634, gain = 32;
    bool known = false;  // the colour of the light

    uint32_t code() const { return gain_code(gain) << 16 | lines; }

    // Looks at a picture. True if the next ones need another exposure.
    bool look(const uint8_t *in, Colors *c) {
        int64_t green = 0, weight = 0, r = 0, g = 0, b = 0;
        for (int y = 10; y < H; y += 32)
            for (int x = 16; x < W; x += 32) {
                const uint8_t *p = in + y * W + x, *q = p + W;
                const int v = (p[0] + q[1]) / 2, w = abs(y - H / 2) < H / 4 && abs(x - W / 2) < W / 4 ? 3 : 1;
                green += w * (v > BLACK ? v - BLACK : 0);
                weight += w;
                if (v > 230 || p[1] > 230 || q[0] > 230 || v < BLACK + 4) continue;
                g += v - BLACK;
                r += p[1] > BLACK ? p[1] - BLACK : 0;
                b += q[0] > BLACK ? q[0] - BLACK : 0;
            }
        // On average the world is grey.
        if (r > 400 && b > 400) {
            auto fit = [](float v) { return v < .9f ? .9f : v > 3.5f ? 3.5f : v; };
            const float part = known ? .1f : 1;
            c->red += (fit(float(g) / r) - c->red) * part;
            c->blue += (fit(float(g) / b) - c->blue) * part;
            known = true;
        }
        float more = 45.f * weight / (green + 1);
        if (more > .9f && more < 1.1f) return false;
        more = more < .25f ? .25f : more > 4 ? 4 : more;
        int total = lrintf(lines * gain * more);
        const int l = lines, n = gain;
        total = total < 4 * 32 ? 4 * 32 : total > 951 * 508 ? 951 * 508 : total;
        // Lamps flicker 100 times a second, that is every 317 lines.
        lines = total >= 951 * 32 ? 951 : total >= 634 * 32 ? 634 : total >= 317 * 32 ? 317 : total / 32;
        gain = total / lines;
        gain = gain < 32 ? 32 : gain > 508 ? 508 : gain;
        return l != lines || n != gain;
    }
};

// How much neighbours differ in the middle of the picture.
inline int64_t sharpness(const uint8_t *in) {
    int64_t sum = 0;
    for (int y = H / 3 & ~1; y < H * 2 / 3; y += 4) {
        const uint8_t *p = in + y * W;
        for (int x = W / 3 & ~1; x < W * 2 / 3; x += 2) {
            const int d = p[x] - p[x + 2];
            sum += d * d;
        }
    }
    return sum;
}

}  // namespace raw
