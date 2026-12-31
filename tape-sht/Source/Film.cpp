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
    const auto& f = *decoder->frame;
    const int half = height / 2, w = juce::jmin (width, target.getWidth(), below.getWidth()), h = juce::jmin (half, target.getHeight(), below.getHeight());
    const juce::Image::BitmapData in (below, juce::Image::BitmapData::readOnly);
    juce::Image::BitmapData out (target, juce::Image::BitmapData::writeOnly);
    for (int y = 0; y < h; ++y)
    {
        const auto* l = f.y.data + (size_t) y * f.y.width;
        const auto* a = f.y.data + (size_t) (y + half) * f.y.width;
        const auto* cb = f.cb.data + (size_t) (y >> 1) * f.cb.width;
        const auto* cr = f.cr.data + (size_t) (y >> 1) * f.cr.width;
        const auto* s = reinterpret_cast<const juce::PixelARGB*> (in.getLinePointer (y));
        auto* d = reinterpret_cast<juce::PixelARGB*> (out.getLinePointer (y));
        for (int x = 0; x < w; ++x)
        {
            // Almost clear counts as clear and almost shut as shut, so the clip's packing doesn't show.
            const int through = Decoder::clip (((a[x] - 16) * 19077 >> 14) * 266 / 256 - 4);
            const auto c = Decoder::colours (cb[x >> 1], cr[x >> 1]);
            const int v = (l[x] - 17) * 19077 + 8192;
            auto mix = [through] (int under, int over) { return (juce::uint8) juce::jmin (255, Decoder::clip (over >> 14) + (under * through + 127) / 255); };
            d[x].setARGB (255, mix (s[x].getRed(), v + c.r), mix (s[x].getGreen(), v + c.g), mix (s[x].getBlue(), v + c.b));
        }
    }
}
