#include "Film.h"

#if defined (__clang__) || defined (__GNUC__)
 #pragma GCC diagnostic push
 #pragma GCC diagnostic ignored "-Wall"
 #pragma GCC diagnostic ignored "-Wfloat-equal"
 #pragma GCC diagnostic ignored "-Wextra"
 #pragma GCC diagnostic ignored "-Wconversion"
 #pragma GCC diagnostic ignored "-Wsign-conversion"
 #pragma GCC diagnostic ignored "-Wsign-compare"
 #pragma GCC diagnostic ignored "-Wold-style-cast"
 #pragma GCC diagnostic ignored "-Wshadow"
 #pragma GCC diagnostic ignored "-Wcast-align"
 #pragma GCC diagnostic ignored "-Wcast-qual"
 #pragma GCC diagnostic ignored "-Wunused-function"
 #pragma GCC diagnostic ignored "-Wzero-as-null-pointer-constant"
 #pragma GCC diagnostic ignored "-Wswitch-enum"
#elif defined (_MSC_VER)
 #pragma warning (push, 0)
 #pragma warning (disable : 4244 4267 4996 4456 4457 4100 4505)
#endif

#define PLM_NO_STDIO
#define PL_MPEG_IMPLEMENTATION
#include "../ThirdParty/pl_mpeg.h"

#if defined (__clang__) || defined (__GNUC__)
 #pragma GCC diagnostic pop
#elif defined (_MSC_VER)
 #pragma warning (pop)
#endif

struct Film::Decoder
{
    plm_video_t* video = nullptr;
    plm_buffer_t* buffer = nullptr;
    plm_frame_t* frame = nullptr;
    const uint8_t* rest = nullptr;       // what the decoder hasn't been given yet
    size_t restSize = 0;

    // The decoder tidies up what it has read after every frame, so it gets the clip in small helpings.
    bool feed()
    {
        if (restSize == 0)
            return false;
        const auto n = juce::jmin (restSize, (size_t) 65536);
        plm_buffer_write (buffer, const_cast<uint8_t*> (rest), n);
        rest += n;
        restSize -= n;
        if (restSize == 0)
            plm_buffer_signal_end (buffer);
        return true;
    }

    ~Decoder() { if (video != nullptr) plm_video_destroy (video); }

    // One line of colours. The clip stores one colour value for every two by two pixels.
    struct Colours { int r, g, b; };
    static Colours colours (int cb, int cr) { cb -= 128; cr -= 128; return { 26149 * cr, -6419 * cb - 13320 * cr, 33050 * cb }; }
    static int clip (int v) { return v < 0 ? 0 : v > 255 ? 255 : v; }
};

Film::Film (const void* data, int size)
{
    decoder = std::make_unique<Decoder>();
    decoder->rest = static_cast<const uint8_t*> (data);
    decoder->restSize = (size_t) juce::jmax (0, size);
    decoder->buffer = plm_buffer_create_with_capacity (1 << 19);
    decoder->feed();
    decoder->video = plm_video_create_with_buffer (decoder->buffer, 1);
    width  = plm_video_get_width (decoder->video);
    height = plm_video_get_height (decoder->video);
}

Film::~Film() = default;

bool Film::show (int frame)
{
    bool fresh = false;
    while (width > 0 && frameShown < frame)
    {
        auto* next = plm_video_decode (decoder->video);
        while (next == nullptr && decoder->feed())
            next = plm_video_decode (decoder->video);
        if (next == nullptr)
            break;
        decoder->frame = next;
        ++frameShown;
        fresh = true;
    }
    return fresh;
}

void Film::copyTo (juce::Image& target) const
{
    if (decoder->frame == nullptr)
        return;
    const auto& f = *decoder->frame;
    juce::Image::BitmapData out (target, juce::Image::BitmapData::writeOnly);
    for (int y = 0; y < juce::jmin (height, target.getHeight()); ++y)
    {
        const auto* l = f.y.data + (size_t) y * f.y.width;
        const auto* cb = f.cb.data + (size_t) (y >> 1) * f.cb.width;
        const auto* cr = f.cr.data + (size_t) (y >> 1) * f.cr.width;
        auto* d = reinterpret_cast<juce::PixelARGB*> (out.getLinePointer (y));
        for (int x = 0; x < juce::jmin (width, target.getWidth()); ++x)
        {
            const auto c = Decoder::colours (cb[x >> 1], cr[x >> 1]);
            const int v = (l[x] - 16) * 19077 + 8192;
            d[x].setARGB (255, (juce::uint8) Decoder::clip ((v + c.r) >> 14), (juce::uint8) Decoder::clip ((v + c.g) >> 14), (juce::uint8) Decoder::clip ((v + c.b) >> 14));
        }
    }
}

void Film::layOver (const juce::Image& below, juce::Image& target) const
{
    if (decoder->frame == nullptr)
        return;
    jassert (below.getBounds() == target.getBounds());
    const auto& f = *decoder->frame;
    const int half = height / 2, w = target.getWidth(), h = target.getHeight();
    const bool sameSize = w == width && h == half;
    const juce::Image::BitmapData in (below, juce::Image::BitmapData::readOnly);
    juce::Image::BitmapData out (target, juce::Image::BitmapData::writeOnly);

    // A smaller window gets a smaller picture straight away: which clip pixels each of its
    // columns falls between, and how far along.
    struct Column { int at, part; };
    std::vector<Column> columns ((size_t) w);
    for (int x = 0; x < w; ++x)
    {
        const float p = juce::jlimit (0.0f, (float) width - 1.01f, ((float) x + 0.5f) * (float) width / (float) w - 0.5f);
        columns[(size_t) x] = { (int) p, (int) ((p - std::floor (p)) * 64.0f) };
    }
    std::vector<uint8_t> lines ((size_t) (width + w) * 2);
    auto *tallL = lines.data(), *tallA = tallL + width, *lineL = tallA + width, *lineA = lineL + w;
    std::vector<int16_t> work ((size_t) (w + 2) * 3);
    auto *addR = work.data(), *addG = addR + w + 2, *addB = addG + w + 2;
    int chromaRow = -1;

    // Plain loops over small whole numbers, which the compiler turns into eight or sixteen
    // pixels at a time.
    for (int y = 0; y < h; ++y)
    {
        const float q = juce::jlimit (0.0f, (float) half - 1.01f, ((float) y + 0.5f) * (float) half / (float) h - 0.5f);
        const int row = (int) q, part = (int) ((q - (float) row) * 64.0f);
        const auto* l = f.y.data + (size_t) row * f.y.width;
        const auto* a = f.y.data + (size_t) (row + half) * f.y.width;
        if (! sameSize)
        {
            auto blendRows = [this, part, &f] (const uint8_t* s, uint8_t* d)
            {
                const auto* next = s + f.y.width;
                for (int x = 0; x < width; ++x)
                    d[x] = (uint8_t) ((s[x] * (64 - part) + next[x] * part + 32) >> 6);
            };
            blendRows (l, tallL);
            blendRows (a, tallA);
            for (int x = 0; x < w; ++x)
            {
                const auto c = columns[(size_t) x];
                lineL[x] = (uint8_t) ((tallL[c.at] * (64 - c.part) + tallL[c.at + 1] * c.part + 32) >> 6);
                lineA[x] = (uint8_t) ((tallA[c.at] * (64 - c.part) + tallA[c.at + 1] * c.part + 32) >> 6);
            }
            l = lineL;
            a = lineA;
        }

        if (const int c = (row + (part >= 32 ? 1 : 0)) >> 1; c != chromaRow)
        {
            chromaRow = c;
            const auto* cb = f.cb.data + (size_t) c * f.cb.width;
            const auto* cr = f.cr.data + (size_t) c * f.cr.width;
            for (int x = 0; x < w; ++x)
            {
                const int at = (columns[(size_t) x].at + (columns[(size_t) x].part >= 32 ? 1 : 0)) >> 1;
                const int u = cb[at] - 128, v = cr[at] - 128;
                addR[x] = (int16_t) ((102 * v + 32) >> 6);
                addG[x] = (int16_t) ((32 - 25 * u - 52 * v) >> 6);
                addB[x] = (int16_t) ((129 * u + 32) >> 6);
            }
        }
        const auto* s = reinterpret_cast<const uint32_t*> (in.getLinePointer (y));
        auto* d = reinterpret_cast<uint32_t*> (out.getLinePointer (y));
        for (int x = 0; x < w; ++x)
        {
            // Almost clear counts as clear and almost shut as shut, so the clip's packing doesn't show.
            int through = (a[x] * 155 >> 7) - 23;
            through = through < 0 ? 0 : through > 256 ? 256 : through;
            const int light = l[x] > 17 ? ((l[x] - 17) * 149 + 64) >> 7 : 0;
            const uint32_t under = s[x];
            int r = light + addR[x], g = light + addG[x], b = light + addB[x];
            r = (r < 0 ? 0 : r) + ((int) ((under >> 16) & 255) * through >> 8);
            g = (g < 0 ? 0 : g) + ((int) ((under >> 8) & 255) * through >> 8);
            b = (b < 0 ? 0 : b) + ((int) (under & 255) * through >> 8);
            r = r > 255 ? 255 : r;
            g = g > 255 ? 255 : g;
            b = b > 255 ? 255 : b;
            d[x] = 0xff000000u | (uint32_t) r << 16 | (uint32_t) g << 8 | (uint32_t) b;
        }
    }
}
