#pragma once
// Minimal AudioToolbox/AudioUnit stub header for Linux->macOS cross builds.
// Values copied from Apple's MacOSX10.15 SDK (AUComponent.h, AudioUnitProperties.h).
#include <CoreAudio/CoreAudio.h>

typedef struct OpaqueAudioComponent* AudioComponent;
typedef struct OpaqueAudioComponentInstance* AudioComponentInstance;
typedef AudioComponentInstance AudioUnit;
struct AudioComponentDescription { OSType componentType; OSType componentSubType; OSType componentManufacturer; UInt32 componentFlags; UInt32 componentFlagsMask; };
typedef struct AudioComponentDescription AudioComponentDescription;

#define kAudioOutputUnitProperty_CurrentDevice 2000
#define kAudioOutputUnitProperty_EnableIO 2003
#define kAudioOutputUnitProperty_IsRunning 2001
#define kAudioOutputUnitProperty_SetInputCallback 2005
#define kAudioUnitErr_TooManyFramesToProcess -10874
#define kAudioUnitManufacturer_Apple 0x6170706c
#define kAudioUnitProperty_AudioChannelLayout 19
#define kAudioUnitProperty_MaximumFramesPerSlice 14
#define kAudioUnitProperty_SetRenderCallback 23
#define kAudioUnitProperty_StreamFormat 8
#define kAudioUnitScope_Global 0
#define kAudioUnitScope_Input 1
#define kAudioUnitScope_Output 2
#define kAudioUnitSubType_HALOutput 0x6168616c
#define kAudioUnitSubType_RemoteIO 0x72696f63
#define kAudioUnitType_Output 0x61756f75

typedef void (*AudioUnitPropertyListenerProc)(void* inUserData, AudioUnit inUnit, AudioUnitPropertyID inID, AudioUnitScope inScope, AudioUnitElement inElement);
typedef OSStatus (*AudioUnitRenderCallback)(void* inRefCon, AudioUnitRenderActionFlags* ioActionFlags, const AudioTimeStamp* inTimeStamp, UInt32 inOutputBusNumber, UInt32 inNumberFrames, AudioBufferList* ioData);
struct AURenderCallbackStruct { AudioUnitRenderCallback inputProc; void* inputProcRefCon; };
typedef struct AURenderCallbackStruct AURenderCallbackStruct;
