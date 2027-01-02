// The Sound Test (src/dev/sound_test.cpp): a window of F1's Debug menu that plays any sample of the game's three sound
// banks straight on the port's synthesizer, at a note, volume, pan and reverb of one's choosing, to hear the
// synthesizer by itself. The Sound Player plays the game's songs and effects. C++ only.
//
// Keyboard and mouse only: no game pad button opens it. The Console (F1, Debug, Console) also takes
// sound_test BANK SAMPLE [NOTE VOLUME PAN REVERB] and sound_test_stop. Only whether the window shows is saved, in
// gSoundTestShown.
//
// Adapted from Turnbuckle Dive's src/dev/sound_test.h (MIT, Copyright (c) 2026 soulsdweeb212).
#ifndef FM_SOUND_TEST_H
#define FM_SOUND_TEST_H

#include <memory>

namespace Fast {
class Fast3dWindow;
} // namespace Fast

namespace fm {

// The window's name in the Debug menu, and the settings file's name for whether it shows.
constexpr const char* kSoundTestWindow = "Sound Test";
constexpr const char* kSoundTestShown = "gSoundTestShown";

// Adds the window, hidden unless the settings file says otherwise, and its console commands. Call it once, after
// StartLibUltraShip and before AddDebugMenu (src/debug.h), and list kSoundTestWindow in the Debug menu.
void AddSoundTest(const std::shared_ptr<Fast::Fast3dWindow>& window);

} // namespace fm

#endif
