#pragma once
#include <juce_graphics/juce_graphics.h>
#include <cstring>
#if ! defined (__clang__) && (defined (_M_X64) || defined (__SSE2__))
 #include <emmintrin.h>
#endif

namespace stg::art
{

/** Premultiplied 32-bit pixels, two channels at a time. */
inline constexpr juce::uint32 everyOtherChannel = 0x00ff00ffu;

/** A pixel at `share` (0..256) of its strength. */
inline juce::uint32 part (juce::uint32 p, juce::uint32 share) noexcept
{
    constexpr juce::uint32 half = 0x00800080u;
    return ((((p & everyOtherChannel) * share + half) >> 8) & everyOtherChannel) | ((((p >> 8) & everyOtherChannel) * share + half) & ~everyOtherChannel);
}

/** Between two pixels: `share` (0..256) of the way from a to b. */
inline juce::uint32 between (juce::uint32 a, juce::uint32 b, juce::uint32 share) noexcept
{
    constexpr juce::uint32 half = 0x00800080u;
    const juce::uint32 rest = 256u - share;
    return ((((a & everyOtherChannel) * rest + (b & everyOtherChannel) * share + half) >> 8) & everyOtherChannel)
         | ((((a >> 8) & everyOtherChannel) * rest + ((b >> 8) & everyOtherChannel) * share + half) & ~everyOtherChannel);
}

/** Between four pixels, two side by side at `a` and the two under them at `b`: `across` (0..256) of 256 to the right, `down` of 256 down. */
inline juce::uint32 between (const juce::uint32* a, const juce::uint32* b, juce::uint32 across, juce::uint32 down) noexcept
{
    constexpr juce::uint32 half = 0x00800080u;
    const juce::uint32 both = (across * down + 128u) >> 8, right = across - both, under = down - both, rest = 256u - across - under;
    return ((((a[0] & everyOtherChannel) * rest + (a[1] & everyOtherChannel) * right + (b[0] & everyOtherChannel) * under + (b[1] & everyOtherChannel) * both + half) >> 8) & everyOtherChannel)
         | ((((a[0] >> 8) & everyOtherChannel) * rest + ((a[1] >> 8) & everyOtherChannel) * right + ((b[0] >> 8) & everyOtherChannel) * under + ((b[1] >> 8) & everyOtherChannel) * both + half) & ~everyOtherChannel);
}

/** `p` laid over another one (no channel comes out above 255, whatever its alpha). */
inline juce::uint32 over (juce::uint32 under, juce::uint32 p) noexcept
{
    const juce::uint32 a = p >> 24;
    return p + part (under, 256u - a - (a >> 7));
}

//==============================================================================
/** Four pixels at once, for the loops that a compiler doesn't put together by itself: the same arithmetic, to the bit. */
#if defined (__clang__)
typedef juce::uint32 Four __attribute__ ((vector_size (16)));
inline Four four (juce::uint32 all) noexcept                                { return Four { all, all, all, all }; }
inline Four four (juce::uint32 a, juce::uint32 b, juce::uint32 c, juce::uint32 d) noexcept { return Four { a, b, c, d }; }
inline Four load (const juce::uint32* p) noexcept                           { Four v; std::memcpy (&v, p, sizeof (v)); return v; }
inline void store (juce::uint32* p, Four v) noexcept                        { std::memcpy (p, &v, sizeof (v)); }
/** sum + a x b, of the lower and the upper 16 bits of each by themselves (nothing may come out above 65535). */
inline Four plusTimes (Four sum, Four a, Four b) noexcept
{
    typedef juce::uint16 Halves __attribute__ ((vector_size (16)));
    return (Four) ((Halves) sum + (Halves) a * (Halves) b);
}
/** Two neighbours from each of four places: the left ones, the right ones. */
inline void loadPairs (const juce::uint32* const (&from)[4], std::ptrdiff_t ahead, Four& left, Four& right) noexcept
{
    typedef juce::uint32 Two __attribute__ ((vector_size (8)));
    Two p[4];
    for (int i = 0; i < 4; ++i) std::memcpy (&p[i], from[i] + ahead, sizeof (Two));
    const Four ab = __builtin_shufflevector (p[0], p[1], 0, 1, 2, 3), cd = __builtin_shufflevector (p[2], p[3], 0, 1, 2, 3);
    left = __builtin_shufflevector (ab, cd, 0, 2, 4, 6);
    right = __builtin_shufflevector (ab, cd, 1, 3, 5, 7);
}
#elif defined (_M_X64) || defined (__SSE2__)
struct Four { __m128i v; };
inline Four operator+ (Four a, Four b) noexcept                             { return { _mm_add_epi32 (a.v, b.v) }; }
inline Four operator- (Four a, Four b) noexcept                             { return { _mm_sub_epi32 (a.v, b.v) }; }
inline Four operator& (Four a, Four b) noexcept                             { return { _mm_and_si128 (a.v, b.v) }; }
inline Four operator| (Four a, Four b) noexcept                             { return { _mm_or_si128 (a.v, b.v) }; }
inline Four operator>> (Four a, int n) noexcept                             { return { _mm_srli_epi32 (a.v, n) }; }
inline Four operator<< (Four a, int n) noexcept                             { return { _mm_slli_epi32 (a.v, n) }; }
inline Four four (juce::uint32 all) noexcept                                { return { _mm_set1_epi32 ((int) all) }; }
inline Four four (juce::uint32 a, juce::uint32 b, juce::uint32 c, juce::uint32 d) noexcept { return { _mm_set_epi32 ((int) d, (int) c, (int) b, (int) a) }; }
inline Four load (const juce::uint32* p) noexcept                           { return { _mm_loadu_si128 (reinterpret_cast<const __m128i*> (p)) }; }
inline void store (juce::uint32* p, Four a) noexcept                        { _mm_storeu_si128 (reinterpret_cast<__m128i*> (p), a.v); }
inline Four plusTimes (Four sum, Four a, Four b) noexcept                   { return { _mm_add_epi16 (sum.v, _mm_mullo_epi16 (a.v, b.v)) }; }
inline void loadPairs (const juce::uint32* const (&from)[4], std::ptrdiff_t ahead, Four& left, Four& right) noexcept
{
    auto two = [&from, ahead] (int i) { return _mm_loadl_epi64 (reinterpret_cast<const __m128i*> (from[i] + ahead)); };
    const __m128i ac = _mm_unpacklo_epi32 (two (0), two (2)), bd = _mm_unpacklo_epi32 (two (1), two (3));      // a0 c0 a1 c1, b0 d0 b1 d1
    left = { _mm_unpacklo_epi32 (ac, bd) };
    right = { _mm_unpackhi_epi32 (ac, bd) };
}
#else
struct Four { juce::uint32 v[4]; };
template <typename Op> Four each (Four a, Four b, Op&& op) noexcept         { for (int i = 0; i < 4; ++i) a.v[i] = op (a.v[i], b.v[i]); return a; }
inline Four operator+ (Four a, Four b) noexcept                             { return each (a, b, [] (auto x, auto y) { return x + y; }); }
inline Four operator- (Four a, Four b) noexcept                             { return each (a, b, [] (auto x, auto y) { return x - y; }); }
inline Four operator& (Four a, Four b) noexcept                             { return each (a, b, [] (auto x, auto y) { return x & y; }); }
inline Four operator| (Four a, Four b) noexcept                             { return each (a, b, [] (auto x, auto y) { return x | y; }); }
inline Four operator>> (Four a, int n) noexcept                             { return each (a, a, [n] (auto x, auto) { return x >> n; }); }
inline Four operator<< (Four a, int n) noexcept                             { return each (a, a, [n] (auto x, auto) { return x << n; }); }
inline Four four (juce::uint32 all) noexcept                                { return { { all, all, all, all } }; }
inline Four four (juce::uint32 a, juce::uint32 b, juce::uint32 c, juce::uint32 d) noexcept { return { { a, b, c, d } }; }
inline Four load (const juce::uint32* p) noexcept                           { return four (p[0], p[1], p[2], p[3]); }
inline void store (juce::uint32* p, Four a) noexcept                        { for (int i = 0; i < 4; ++i) p[i] = a.v[i]; }
inline Four plusTimes (Four sum, Four a, Four b) noexcept
{
    return sum + each (a, b, [] (auto x, auto y) { return (((x >> 16) * (y >> 16)) << 16) + (x & 0xffffu) * (y & 0xffffu); });
}
inline void loadPairs (const juce::uint32* const (&from)[4], std::ptrdiff_t ahead, Four& left, Four& right) noexcept
{
    for (int i = 0; i < 4; ++i)
    {
        left.v[i] = from[i][ahead];
        right.v[i] = from[i][ahead + 1];
    }
}
#endif

/** Four pixels at `share` (0..256, in both halves) of their strength; and four pixels laid over others. */
inline Four part (Four p, Four share) noexcept
{
    const Four odd = four (everyOtherChannel), half = four (0x00800080u);
    return ((plusTimes (half, p & odd, share) >> 8) & odd) | (plusTimes (half, (p >> 8) & odd, share) & four (~everyOtherChannel));
}
inline Four over (Four under, Four p) noexcept
{
    const Four a = p >> 24, keep = four (256u) - a - (a >> 7);
    return p + part (under, keep | (keep << 16));
}

/** Four times between two pixels: each its own share (0..256) of the way from a to b. */
inline Four between (Four a, Four b, Four share) noexcept
{
    const Four odd = four (everyOtherChannel), half = four (0x00800080u), s = share | (share << 16), rest = four (0x01000100u) - s;
    const Four low = plusTimes (plusTimes (half, a & odd, rest), b & odd, s);
    const Four high = plusTimes (plusTimes (half, (a >> 8) & odd, rest), (b >> 8) & odd, s);
    return ((low >> 8) & odd) | (high & four (~everyOtherChannel));
}

/** Four times between four pixels: a and b side by side, c and d under them. */
inline Four between (Four a, Four b, Four c, Four d, Four across, Four down) noexcept
{
    const Four odd = four (everyOtherChannel), half = four (0x00800080u), x = across | (across << 16), y = down | (down << 16);
    const Four both = (plusTimes (half, x, y) >> 8) & odd, right = x - both, under = y - both, rest = four (0x01000100u) - x - under;
    const Four low = plusTimes (plusTimes (plusTimes (plusTimes (half, a & odd, rest), b & odd, right), c & odd, under), d & odd, both);
    const Four high = plusTimes (plusTimes (plusTimes (plusTimes (half, (a >> 8) & odd, rest), (b >> 8) & odd, right), (c >> 8) & odd, under), (d >> 8) & odd, both);
    return ((low >> 8) & odd) | (high & four (~everyOtherChannel));
}

} // namespace stg::art
