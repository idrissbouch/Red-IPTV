#include "media/codec.h"

#include "core/util.h"

namespace media {
namespace {

bool has(const std::string& haystack, const char* needle) {
    return core::containsNoCase(haystack, needle);
}

}  // namespace

const char* codecName(Codec codec) {
    switch (codec) {
        case Codec::H264: return "H.264";
        case Codec::H265: return "H.265";
        case Codec::Av1: return "AV1";
        case Codec::Vp9: return "VP9";
        case Codec::Vvc: return "VVC";
        case Codec::Unknown: break;
    }
    return "";
}

bool codecSupported(Codec codec) {
    return codec == Codec::Unknown || codec == Codec::H264 || codec == Codec::H265;
}

const char* codecNote(Codec codec) {
    switch (codec) {
        case Codec::H264: return "AVC — decoded by the PS4 video hardware.";
        case Codec::H265: return "HEVC — decoded by the PS4 video hardware.";
        case Codec::Av1: return "AV1 has no PS4 hardware decoder, so this stream cannot play.";
        case Codec::Vp9: return "VP9 has no PS4 hardware decoder, so this stream cannot play.";
        case Codec::Vvc: return "VVC/H.266 has no PS4 hardware decoder, so this stream cannot play.";
        case Codec::Unknown: break;
    }
    return "";
}

Codec codecFromString(const std::string& text) {
    if (text.empty()) return Codec::Unknown;

    if (has(text, "hevc") || has(text, "h265") || has(text, "h.265") || has(text, "hev1") ||
        has(text, "hvc1") || has(text, "x265")) {
        return Codec::H265;
    }
    if (has(text, "avc") || has(text, "h264") || has(text, "h.264") || has(text, "x264")) {
        return Codec::H264;
    }
    if (has(text, "av01") || has(text, "av1")) return Codec::Av1;
    if (has(text, "vp09") || has(text, "vp9")) return Codec::Vp9;
    if (has(text, "vvc") || has(text, "h266") || has(text, "h.266")) return Codec::Vvc;
    return Codec::Unknown;
}

Codec codecFromUrl(const std::string& url) {
    // Only containers that imply a codec are reported; .mkv/.ts/.mp4 carry
    // anything, so guessing from them would mislabel channels.
    const std::string extension = core::toLower(core::fileExtension(url));
    if (extension == "webm") return Codec::Vp9;
    if (extension == "ivf") return Codec::Av1;
    return codecFromString(url);
}

}  // namespace media
