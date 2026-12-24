#pragma once
// Minimal CoreAudio stub header for Linux->macOS cross builds (no Apple SDK here).
// Every constant value below was copied from Apple's MacOSX10.15 SDK headers
// (CoreAudioBaseTypes.h, AudioHardwareBase.h, AudioHardware.h). miniaudio
// dlopens the real frameworks at runtime, so only declarations live here.
#include <CoreFoundation/CoreFoundation.h>
#include <stdint.h>
#include <stddef.h>

#define MAC_OS_X_VERSION_10_8 1080
#define MAC_OS_X_VERSION_MIN_REQUIRED 1080

typedef double Float64;
typedef float Float32;
typedef uint32_t UInt32;
typedef uint16_t UInt16;
typedef uint8_t UInt8;
typedef int32_t SInt32;
typedef int16_t SInt16;
typedef int8_t SInt8;
typedef uint64_t UInt64;
typedef int64_t SInt64;
typedef SInt32 OSStatus;
typedef UInt32 OSType;
typedef UInt32 AudioFormatID;
typedef UInt32 AudioFormatFlags;
typedef UInt32 AudioObjectID;
typedef UInt32 AudioObjectPropertySelector;
typedef UInt32 AudioObjectPropertyScope;
typedef UInt32 AudioObjectPropertyElement;
typedef UInt32 AudioDeviceID;
typedef UInt32 AudioStreamID;
typedef UInt32 AudioUnitPropertyID;
typedef UInt32 AudioUnitScope;
typedef UInt32 AudioUnitElement;
typedef UInt32 AudioUnitRenderActionFlags;
typedef UInt32 AudioChannelLabel;
typedef UInt32 AudioChannelLayoutTag;

struct AudioStreamBasicDescription {
    Float64 mSampleRate;
    AudioFormatID mFormatID;
    AudioFormatFlags mFormatFlags;
    UInt32 mBytesPerPacket;
    UInt32 mFramesPerPacket;
    UInt32 mBytesPerFrame;
    UInt32 mChannelsPerFrame;
    UInt32 mBitsPerChannel;
    UInt32 mReserved;
};
typedef struct AudioStreamBasicDescription AudioStreamBasicDescription;
struct AudioBuffer { UInt32 mNumberChannels; UInt32 mDataByteSize; void* mData; };
typedef struct AudioBuffer AudioBuffer;
struct AudioBufferList { UInt32 mNumberBuffers; AudioBuffer mBuffers[1]; };
typedef struct AudioBufferList AudioBufferList;
struct AudioChannelDescription { AudioChannelLabel mChannelLabel; UInt32 mChannelFlags; Float32 mCoordinates[3]; };
typedef struct AudioChannelDescription AudioChannelDescription;
struct AudioChannelLayout { AudioChannelLayoutTag mChannelLayoutTag; UInt32 mChannelBitmap; UInt32 mNumberChannelDescriptions; AudioChannelDescription mChannelDescriptions[1]; };
typedef struct AudioChannelLayout AudioChannelLayout;
struct AudioValueRange { Float64 mMinimum; Float64 mMaximum; };
typedef struct AudioValueRange AudioValueRange;
struct AudioSampleRateRange { Float64 mMinimum; Float64 mMaximum; };
typedef struct AudioSampleRateRange AudioSampleRateRange;
struct AudioObjectPropertyAddress { AudioObjectPropertySelector mSelector; AudioObjectPropertyScope mScope; AudioObjectPropertyElement mElement; };
typedef struct AudioObjectPropertyAddress AudioObjectPropertyAddress;
typedef OSStatus (*AudioObjectPropertyListenerProc)(AudioObjectID inObjectID, UInt32 inNumberAddresses, const AudioObjectPropertyAddress* inAddresses, void* inClientData);
struct SMPTETime { SInt16 mSubframes; SInt16 mSubframeDivisor; UInt32 mCounter; UInt32 mType; UInt32 mFlags; SInt16 mHours; SInt16 mMinutes; SInt16 mSeconds; SInt16 mFrames; };
typedef struct SMPTETime SMPTETime;
typedef UInt32 AudioTimeStampFlags;
struct AudioTimeStamp { Float64 mSampleTime; UInt64 mHostTime; Float64 mRateScalar; UInt64 mWordClockTime; SMPTETime mSMPTETime; AudioTimeStampFlags mFlags; UInt32 mReserved; };
typedef struct AudioTimeStamp AudioTimeStamp;

#define kAudioChannelBit_Center (1U<<2)
#define kAudioChannelBit_CenterSurround (1U<<8)
#define kAudioChannelBit_LFEScreen (1U<<3)
#define kAudioChannelBit_Left (1U<<0)
#define kAudioChannelBit_LeftCenter (1U<<6)
#define kAudioChannelBit_LeftSurround (1U<<4)
#define kAudioChannelBit_LeftSurroundDirect (1U<<9)
#define kAudioChannelBit_Right (1U<<1)
#define kAudioChannelBit_RightCenter (1U<<7)
#define kAudioChannelBit_RightSurround (1U<<5)
#define kAudioChannelBit_RightSurroundDirect (1U<<10)
#define kAudioChannelBit_TopBackCenter (1U<<16)
#define kAudioChannelBit_TopBackLeft (1U<<15)
#define kAudioChannelBit_TopBackRight (1U<<17)
#define kAudioChannelBit_TopCenterSurround (1U<<11)
#define kAudioChannelBit_VerticalHeightCenter (1U<<13)
#define kAudioChannelBit_VerticalHeightLeft (1U<<12)
#define kAudioChannelBit_VerticalHeightRight (1U<<14)
#define kAudioChannelLabel_Ambisonic_W 200
#define kAudioChannelLabel_Ambisonic_X 201
#define kAudioChannelLabel_Ambisonic_Y 202
#define kAudioChannelLabel_Ambisonic_Z 203
#define kAudioChannelLabel_Center 3
#define kAudioChannelLabel_CenterSurround 9
#define kAudioChannelLabel_CenterSurroundDirect 44
#define kAudioChannelLabel_ClickTrack 304
#define kAudioChannelLabel_DialogCentricMix 43
#define kAudioChannelLabel_Discrete 400
#define kAudioChannelLabel_Discrete_0 (1U<<16) | 0
#define kAudioChannelLabel_Discrete_1 (1U<<16) | 1
#define kAudioChannelLabel_Discrete_10 (1U<<16) | 10
#define kAudioChannelLabel_Discrete_11 (1U<<16) | 11
#define kAudioChannelLabel_Discrete_12 (1U<<16) | 12
#define kAudioChannelLabel_Discrete_13 (1U<<16) | 13
#define kAudioChannelLabel_Discrete_14 (1U<<16) | 14
#define kAudioChannelLabel_Discrete_15 (1U<<16) | 15
#define kAudioChannelLabel_Discrete_2 (1U<<16) | 2
#define kAudioChannelLabel_Discrete_3 (1U<<16) | 3
#define kAudioChannelLabel_Discrete_4 (1U<<16) | 4
#define kAudioChannelLabel_Discrete_5 (1U<<16) | 5
#define kAudioChannelLabel_Discrete_6 (1U<<16) | 6
#define kAudioChannelLabel_Discrete_65535 (1U<<16) | 65535
#define kAudioChannelLabel_Discrete_7 (1U<<16) | 7
#define kAudioChannelLabel_Discrete_8 (1U<<16) | 8
#define kAudioChannelLabel_Discrete_9 (1U<<16) | 9
#define kAudioChannelLabel_ForeignLanguage 305
#define kAudioChannelLabel_HOA_ACN 500
#define kAudioChannelLabel_HOA_ACN_0 (2U << 16) | 0
#define kAudioChannelLabel_HOA_ACN_1 (2U << 16) | 1
#define kAudioChannelLabel_HOA_ACN_10 (2U << 16) | 10
#define kAudioChannelLabel_HOA_ACN_11 (2U << 16) | 11
#define kAudioChannelLabel_HOA_ACN_12 (2U << 16) | 12
#define kAudioChannelLabel_HOA_ACN_13 (2U << 16) | 13
#define kAudioChannelLabel_HOA_ACN_14 (2U << 16) | 14
#define kAudioChannelLabel_HOA_ACN_15 (2U << 16) | 15
#define kAudioChannelLabel_HOA_ACN_2 (2U << 16) | 2
#define kAudioChannelLabel_HOA_ACN_3 (2U << 16) | 3
#define kAudioChannelLabel_HOA_ACN_4 (2U << 16) | 4
#define kAudioChannelLabel_HOA_ACN_5 (2U << 16) | 5
#define kAudioChannelLabel_HOA_ACN_6 (2U << 16) | 6
#define kAudioChannelLabel_HOA_ACN_65024 (2U << 16) | 65024
#define kAudioChannelLabel_HOA_ACN_7 (2U << 16) | 7
#define kAudioChannelLabel_HOA_ACN_8 (2U << 16) | 8
#define kAudioChannelLabel_HOA_ACN_9 (2U << 16) | 9
#define kAudioChannelLabel_Haptic 45
#define kAudioChannelLabel_HeadphonesLeft 301
#define kAudioChannelLabel_HeadphonesRight 302
#define kAudioChannelLabel_HearingImpaired 40
#define kAudioChannelLabel_LFE2 37
#define kAudioChannelLabel_LFEScreen 4
#define kAudioChannelLabel_Left 1
#define kAudioChannelLabel_LeftCenter 7
#define kAudioChannelLabel_LeftSurround 5
#define kAudioChannelLabel_LeftSurroundDirect 10
#define kAudioChannelLabel_LeftTotal 38
#define kAudioChannelLabel_LeftWide 35
#define kAudioChannelLabel_MS_Mid 204
#define kAudioChannelLabel_MS_Side 205
#define kAudioChannelLabel_Mono 42
#define kAudioChannelLabel_Narration 41
#define kAudioChannelLabel_RearSurroundLeft 33
#define kAudioChannelLabel_RearSurroundRight 34
#define kAudioChannelLabel_Right 2
#define kAudioChannelLabel_RightCenter 8
#define kAudioChannelLabel_RightSurround 6
#define kAudioChannelLabel_RightSurroundDirect 11
#define kAudioChannelLabel_RightTotal 39
#define kAudioChannelLabel_RightWide 36
#define kAudioChannelLabel_TopBackCenter 17
#define kAudioChannelLabel_TopBackLeft 16
#define kAudioChannelLabel_TopBackRight 18
#define kAudioChannelLabel_TopCenterSurround 12
#define kAudioChannelLabel_Unknown 0xFFFFFFFF
#define kAudioChannelLabel_Unused 0
#define kAudioChannelLabel_UseCoordinates 100
#define kAudioChannelLabel_VerticalHeightCenter 14
#define kAudioChannelLabel_VerticalHeightLeft 13
#define kAudioChannelLabel_VerticalHeightRight 15
#define kAudioChannelLabel_XY_X 206
#define kAudioChannelLabel_XY_Y 207
#define kAudioChannelLayoutTag_Ambisonic_B_Format (107U<<16) | 4
#define kAudioChannelLayoutTag_Binaural (106U<<16) | 2
#define kAudioChannelLayoutTag_Hexagonal (110U<<16) | 6
#define kAudioChannelLayoutTag_MatrixStereo (103U<<16) | 2
#define kAudioChannelLayoutTag_MidSide (104U<<16) | 2
#define kAudioChannelLayoutTag_Mono (100U<<16) | 1
#define kAudioChannelLayoutTag_Octagonal (111U<<16) | 8
#define kAudioChannelLayoutTag_Pentagonal (109U<<16) | 5
#define kAudioChannelLayoutTag_Quadraphonic (108U<<16) | 4
#define kAudioChannelLayoutTag_Stereo (101U<<16) | 2
#define kAudioChannelLayoutTag_StereoHeadphones (102U<<16) | 2
#define kAudioChannelLayoutTag_UseChannelBitmap (1U<<16) | 0
#define kAudioChannelLayoutTag_UseChannelDescriptions (0U<<16) | 0
#define kAudioChannelLayoutTag_XY (105U<<16) | 2
#define kAudioDevicePermissionsError 0x21686f67
#define kAudioDevicePropertyAvailableNominalSampleRates 0x6e737223
#define kAudioDevicePropertyBufferFrameSize 0x6673697a
#define kAudioDevicePropertyBufferFrameSizeRange 0x66737a23
#define kAudioDevicePropertyDeviceUID 0x75696420
#define kAudioDevicePropertyNominalSampleRate 0x6e737274
#define kAudioDevicePropertyPreferredChannelLayout 0x73726e64
#define kAudioDevicePropertyStreamConfiguration 0x736c6179
#define kAudioDeviceUnsupportedFormatError 0x21646174
#define kAudioFormatFlagIsBigEndian (1U << 1)
#define kAudioFormatFlagIsNonInterleaved (1U << 5)
#define kAudioFormatLinearPCM 0x6c70636d
#define kAudioHardwareBadDeviceError 0x21646576
#define kAudioHardwareBadObjectError 0x216f626a
#define kAudioHardwareBadPropertySizeError 0x2173697a
#define kAudioHardwareBadStreamError 0x21737472
#define kAudioHardwareIllegalOperationError 0x6e6f7065
#define kAudioHardwareNotRunningError 0x73746f70
#define kAudioHardwarePropertyDefaultInputDevice 0x64496e20
#define kAudioHardwarePropertyDefaultOutputDevice 0x644f7574
#define kAudioHardwarePropertyDevices 0x64657623
#define kAudioHardwareUnknownPropertyError 0x77686f3f
#define kAudioHardwareUnspecifiedError 0x77686174
#define kAudioHardwareUnsupportedOperationError 0x756e6f70
#define kAudioObjectPropertyElementMaster 0
#define kAudioObjectPropertyName 0x6c6e616d
#define kAudioObjectPropertyScopeGlobal 0x676c6f62
#define kAudioObjectPropertyScopeInput 0x696e7074
#define kAudioObjectPropertyScopeOutput 0x6f757470
#define kAudioObjectSystemObject 1
#define kAudioStreamPropertyAvailablePhysicalFormats 0x70667461
#define kAudioStreamPropertyAvailableVirtualFormats 0x73666d61
// Aliases that live in AudioHardwareDeprecated.h in the real SDK:
#define kAudioObjectPropertyElementMain kAudioObjectPropertyElementMaster
#define kAudioDevicePropertyDeviceNameCFString kAudioObjectPropertyName
#define kAudioDevicePropertyScopeInput kAudioObjectPropertyScopeInput
#define kAudioDevicePropertyScopeOutput kAudioObjectPropertyScopeOutput

// MacTypes basics + pre-10.x LinearPCM flag names (aliases of the kAudioFormatFlag* values above):
#define noErr 0
#define kLinearPCMFormatFlagIsFloat kAudioFormatFlagIsFloat
#define kLinearPCMFormatFlagIsBigEndian kAudioFormatFlagIsBigEndian
#define kLinearPCMFormatFlagIsSignedInteger kAudioFormatFlagIsSignedInteger
#define kLinearPCMFormatFlagIsPacked kAudioFormatFlagIsPacked
#define kLinearPCMFormatFlagIsAlignedHigh kAudioFormatFlagIsAlignedHigh
#define kLinearPCMFormatFlagIsNonInterleaved kAudioFormatFlagIsNonInterleaved
struct AudioStreamRangedDescription { AudioStreamBasicDescription mFormat; AudioSampleRateRange mSampleRateRange; };
typedef struct AudioStreamRangedDescription AudioStreamRangedDescription;
static inline UInt32 AudioChannelLayoutTag_GetNumberOfChannels(AudioChannelLayoutTag inTag) {
    switch (inTag) {
        case kAudioChannelLayoutTag_Mono: return 1;
        case kAudioChannelLayoutTag_Stereo: case kAudioChannelLayoutTag_StereoHeadphones:
        case kAudioChannelLayoutTag_MatrixStereo: case kAudioChannelLayoutTag_MidSide: return 2;
        case kAudioChannelLayoutTag_Quadraphonic: return 4;
        case kAudioChannelLayoutTag_Pentagonal: return 5;
        case kAudioChannelLayoutTag_Hexagonal: return 6;
        case kAudioChannelLayoutTag_Octagonal: return 8;
        case kAudioChannelLayoutTag_Ambisonic_B_Format: return 4;
        default: { UInt32 n = inTag & 0xFFFF; return n <= 64 ? n : 0; }
    }
}
// Remaining LinearPCM format flags (CoreAudioBaseTypes.h):
#define kAudioFormatFlagIsFloat (1U << 0)
#define kAudioFormatFlagIsSignedInteger (1U << 2)
#define kAudioFormatFlagIsPacked (1U << 3)
#define kAudioFormatFlagIsAlignedHigh (1U << 4)
#define kAudioFormatFlagIsNonMixable (1U << 6)
