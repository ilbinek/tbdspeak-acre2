#pragma once

#include <string>

/*
 * Sounds the game has the plugin play, radio beeps for one. CSoundPlayback puts them
 * into a sound channel of their own, which TeamSpeak hears in its mix. Here the channel
 * is played out at once, without its place, and TBDSpeak plays what came out of it
 * there; for as long as it lasts, it is moved as the player moves.
 */
namespace acre {
    namespace Sounds {
        // The message playLoadedSound, after it has been carried out
        void play(const std::string &message);
        // The player may have moved
        void move();
    }
}
