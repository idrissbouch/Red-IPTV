#pragma once

#include <string>

namespace media {

// The PS4 video decoder is fixed function: through libSceAvPlayer it decodes
// AVC (H.264) and HEVC (H.265) only. AV1, VP9 and VVC have no decode block on
// this hardware and cannot be decoded in real time in software either, so they
// are recognised here in order to say so instead of failing with a black
// screen.
enum class Codec {
    Unknown,
    H264,
    H265,
    Av1,
    Vp9,
    Vvc,
};

const char* codecName(Codec codec);
bool codecSupported(Codec codec);
// One line shown in the UI when a stream cannot be played.
const char* codecNote(Codec codec);

// Detection from a codec string as it appears in an EXTINF attribute or an
// Xtream/DIDL field ("hevc", "avc1.640028", "av01", "vp09", "vvc1").
Codec codecFromString(const std::string& text);
// Weaker guess from a stream URL or file extension, used when no codec field is
// available. Returns Unknown rather than guessing for ambiguous containers.
Codec codecFromUrl(const std::string& url);

}  // namespace media
