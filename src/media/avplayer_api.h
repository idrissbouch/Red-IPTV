#pragma once

// libSceAvPlayer declarations. The OpenOrbis SDK header only contains untyped
// placeholders, so the documented structures and entry points are reproduced
// here. Layouts follow the official SDK ABI as used by other homebrew players;
// do not include <orbis/AvPlayer.h> alongside this header.

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

extern "C" {

typedef void* SceAvPlayerHandle;

typedef enum SceAvPlayerState {
    SCE_AVPLAYER_STATE_STOP = 0x01,
    SCE_AVPLAYER_STATE_READY = 0x02,
    SCE_AVPLAYER_STATE_PLAY = 0x03,
    SCE_AVPLAYER_STATE_PAUSE = 0x04,
    SCE_AVPLAYER_STATE_BUFFERING = 0x05,
    SCE_AVPLAYER_TIMED_TEXT_DELIVERY = 0x10,
    SCE_AVPLAYER_WARNING_ID = 0x20,
    SCE_AVPLAYER_ENCRYPTION = 0x30,
    SCE_AVPLAYER_DRM_ERROR = 0x40,
} SceAvPlayerState;

typedef enum SceAvPlayerStreamType {
    SCE_AVPLAYER_VIDEO = 0,
    SCE_AVPLAYER_AUDIO = 1,
    SCE_AVPLAYER_TIMEDTEXT = 2,
    SCE_AVPLAYER_UNKNOWN = 3,
} SceAvPlayerStreamType;

typedef enum SceAvPlayerDebugLevels {
    SCE_AVPLAYER_DBG_NONE = 0,
    SCE_AVPLAYER_DBG_INFO = 1,
    SCE_AVPLAYER_DBG_WARNINGS = 2,
    SCE_AVPLAYER_DBG_ALL = 3,
} SceAvPlayerDebugLevels;

typedef enum SceAvPlayerVideoDecoderType {
    SCE_AVPLAYER_VIDEO_DECODER_TYPE_DEFAULT = 0,
    SCE_AVPLAYER_VIDEO_DECODER_TYPE_RESERVED1 = 1,
    SCE_AVPLAYER_VIDEO_DECODER_TYPE_SOFTWARE = 2,
} SceAvPlayerVideoDecoderType;

typedef void* (*SceAvPlayerAllocate)(void* argP, uint32_t argAlignment, uint32_t argSize);
typedef void (*SceAvPlayerDeallocate)(void* argP, void* argMemory);
typedef void* (*SceAvPlayerAllocateTexture)(void* argP, uint32_t argAlignment, uint32_t argSize);
typedef void (*SceAvPlayerDeallocateTexture)(void* argP, void* argMemory);

typedef int (*SceAvPlayerOpenFile)(void* argP, const char* argFilename);
typedef int (*SceAvPlayerCloseFile)(void* argP);
typedef int (*SceAvPlayerReadOffsetFile)(void* argP, uint8_t* argBuffer, uint64_t argPosition,
                                        uint32_t argLength);
typedef uint64_t (*SceAvPlayerSizeFile)(void* argP);

typedef void (*SceAvPlayerEventCallback)(void* p, int32_t argEventId, int32_t argSourceId,
                                        void* argEventData);

typedef struct SceAvPlayerMemAllocator {
    void* objectPointer;
    SceAvPlayerAllocate allocate;
    SceAvPlayerDeallocate deallocate;
    SceAvPlayerAllocateTexture allocateTexture;
    SceAvPlayerDeallocateTexture deallocateTexture;
} SceAvPlayerMemAllocator;

typedef struct SceAvPlayerFileReplacement {
    void* objectPointer;
    SceAvPlayerOpenFile open;
    SceAvPlayerCloseFile close;
    SceAvPlayerReadOffsetFile readOffset;
    SceAvPlayerSizeFile size;
} SceAvPlayerFileReplacement;

typedef struct SceAvPlayerEventReplacement {
    void* objectPointer;
    SceAvPlayerEventCallback eventCallback;
} SceAvPlayerEventReplacement;

typedef struct SceAvPlayerInitData {
    SceAvPlayerMemAllocator memoryReplacement;
    SceAvPlayerFileReplacement fileReplacement;
    SceAvPlayerEventReplacement eventReplacement;
    SceAvPlayerDebugLevels debugLevel;
    uint32_t basePriority;
    int32_t numOutputVideoFrameBuffers;
    bool autoStart;
    uint8_t reserved[3];
    const char* defaultLanguage;
} SceAvPlayerInitData;

typedef struct SceAvPlayerAudio {
    uint16_t channelCount;
    uint8_t reserved[2];
    uint32_t sampleRate;
    uint32_t size;
    uint8_t languageCode[4];
} SceAvPlayerAudio;

typedef struct SceAvPlayerVideo {
    uint32_t width;
    uint32_t height;
    float aspectRatio;
    char languageCode[4];
} SceAvPlayerVideo;

typedef struct SceAvPlayerTextPosition {
    uint16_t top;
    uint16_t left;
    uint16_t bottom;
    uint16_t right;
} SceAvPlayerTextPosition;

typedef struct SceAvPlayerTimedText {
    uint8_t languageCode[4];
    uint16_t textSize;
    uint16_t fontSize;
    SceAvPlayerTextPosition position;
} SceAvPlayerTimedText;

typedef union SceAvPlayerStreamDetails {
    uint8_t reserved[16];
    SceAvPlayerAudio audio;
    SceAvPlayerVideo video;
    SceAvPlayerTimedText subs;
} SceAvPlayerStreamDetails;

typedef struct SceAvPlayerFrameInfo {
    uint8_t* pData;
    uint32_t reserved;
    uint64_t timeStamp;
    SceAvPlayerStreamDetails details;
} SceAvPlayerFrameInfo;

typedef struct SceAvPlayerStreamInfo {
    uint32_t type;
    uint8_t reserved[4];
    SceAvPlayerStreamDetails details;
    uint64_t duration;
    uint64_t startTime;
} SceAvPlayerStreamInfo;

typedef struct SceAvPlayerAudioEx {
    uint16_t channelCount;
    uint8_t reserved[2];
    uint32_t sampleRate;
    uint32_t size;
    uint8_t languageCode[4];
    uint8_t reserved1[64];
} SceAvPlayerAudioEx;

typedef struct SceAvPlayerVideoEx {
    uint32_t width;
    uint32_t height;
    float aspectRatio;
    char languageCode[4];
    uint32_t framerate;
    uint32_t cropLeftOffset;
    uint32_t cropRightOffset;
    uint32_t cropTopOffset;
    uint32_t cropBottomOffset;
    uint32_t pitch;
    uint8_t lumaBitDepth;
    uint8_t chromaBitDepth;
    bool videoFullRangeFlag;
    uint8_t reserved1[37];
} SceAvPlayerVideoEx;

typedef struct SceAvPlayerTimedTextEx {
    uint8_t languageCode[4];
    uint8_t reserved[12];
    uint8_t reserved1[64];
} SceAvPlayerTimedTextEx;

typedef union SceAvPlayerStreamDetailsEx {
    SceAvPlayerAudioEx audio;
    SceAvPlayerVideoEx video;
    SceAvPlayerTimedTextEx subs;
    uint8_t reserved[80];
} SceAvPlayerStreamDetailsEx;

typedef struct SceAvPlayerFrameInfoEx {
    void* pData;
    uint32_t reserved;
    uint64_t timeStamp;
    SceAvPlayerStreamDetailsEx details;
} SceAvPlayerFrameInfoEx;

SceAvPlayerHandle sceAvPlayerInit(SceAvPlayerInitData* data);
int32_t sceAvPlayerClose(SceAvPlayerHandle handle);
int32_t sceAvPlayerAddSource(SceAvPlayerHandle handle, const char* filename);
int32_t sceAvPlayerStart(SceAvPlayerHandle handle);
int32_t sceAvPlayerStop(SceAvPlayerHandle handle);
int32_t sceAvPlayerPause(SceAvPlayerHandle handle);
int32_t sceAvPlayerResume(SceAvPlayerHandle handle);
bool sceAvPlayerIsActive(SceAvPlayerHandle handle);
bool sceAvPlayerGetVideoData(SceAvPlayerHandle handle, SceAvPlayerFrameInfo* frameInfo);
bool sceAvPlayerGetVideoDataEx(SceAvPlayerHandle handle, SceAvPlayerFrameInfoEx* frameInfo);
bool sceAvPlayerGetAudioData(SceAvPlayerHandle handle, SceAvPlayerFrameInfo* frameInfo);
uint64_t sceAvPlayerCurrentTime(SceAvPlayerHandle handle);
int32_t sceAvPlayerJumpToTime(SceAvPlayerHandle handle, uint64_t offset);
int32_t sceAvPlayerSetLooping(SceAvPlayerHandle handle, bool loopFlag);
int32_t sceAvPlayerStreamCount(SceAvPlayerHandle handle);
int32_t sceAvPlayerGetStreamInfo(SceAvPlayerHandle handle, uint32_t argStreamID,
                                 SceAvPlayerStreamInfo* argInfo);
int32_t sceAvPlayerEnableStream(SceAvPlayerHandle handle, uint32_t argStreamID);
int32_t sceAvPlayerDisableStream(SceAvPlayerHandle handle, uint32_t argStreamID);
int32_t sceAvPlayerSetAvSyncMode(SceAvPlayerHandle handle, int32_t mode);
int32_t sceAvPlayerPostInit(SceAvPlayerHandle handle, void* data);

}  // extern "C"
