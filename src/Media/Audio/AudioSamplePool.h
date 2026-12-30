#pragma once

#include <list>

#include "Engine/Data/SoundEnums.h"
#include "Engine/Pid.h"

#include "Media/AudioSample.h"

#include "Library/Geometry/Vec.h"

struct AudioSamplePoolEntry {
    AudioSamplePoolEntry(PAudioSample samplePtr, SoundId id, Pid pid, const Vec3f &position = Vec3f()) : samplePtr(samplePtr), id(id), pid(pid), position(position) {}

    PAudioSample samplePtr;
    SoundId id = SOUND_Invalid;
    Pid pid;
    Vec3f position;
};

class AudioSamplePool {
 public:
    explicit AudioSamplePool(bool looping):_looping(looping) {}

    SoundPlaybackResult playNew(PAudioSample sample, PAudioDataSource source, bool positional = false);
    SoundPlaybackResult playUniqueSoundId(PAudioSample sample, PAudioDataSource source, SoundId id, bool positional = false);
    SoundPlaybackResult playUniquePid(PAudioSample sample, PAudioDataSource source, Pid pid, bool positional = false);

    /**
     * Plays the sound of an object the way MM6 does. An object makes one sound at a time, and a different sound replaces
     * the one that's playing.
     *
     * @param sample                    Sample to play the sound with.
     * @param source                    Sound data.
     * @param id                        ID of the sound.
     * @param pid                       Object that makes the sound.
     * @param position                  Where the object is.
     * @param listener                  Where the party is.
     * @param maxSounds                 How many objects of the same type can be heard at once. The nearest ones win.
     * @param positional                Whether the sound fades with the distance.
     * @return                          Playback result, `SOUND_PLAYBACK_SKIPPED` if the object is already making this sound
     *                                  or is too far away.
     */
    SoundPlaybackResult playNearest(PAudioSample sample, PAudioDataSource source, SoundId id, Pid pid, const Vec3f &position,
                                    const Vec3f &listener, int maxSounds, bool positional);

    void pause();
    void resume();
    void stop();
    void stopSoundId(SoundId soundId);
    void stopPid(Pid pid);
    void update();
    void setVolume(float value);

 private:
    std::list<AudioSamplePoolEntry> _samplePool;
    bool _looping = false;
};
