// Plays the controller's sound events (the board's speaker). App calls it from its loop (not the control task).
#pragma once
#include "roaster/Settings.h"

class SoundSink {
public:
    virtual ~SoundSink() = default;
    // Clip /sounds/<soundName(e)>.wav when s.voice and it exists, else a tone pattern; volume s.volume.
    virtual void play(roaster::SoundEvent e, const roaster::SoundSettings& s) = 0;
};
