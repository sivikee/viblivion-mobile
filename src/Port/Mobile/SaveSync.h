// Sync saves (iOS and Android): makes the saves here and those on the player's computer the same, over the local
// network, with ViblivionEverywhere's save server (its src/SaveServer.h has the protocol). The newest copy of a save
// wins, nothing is deleted, and a save about to be replaced is first kept in SaveSyncBackup.
//
// Its button is part of the touch controls' menus (iOS/TouchControls.mm, Android's TouchControls.java). A thread does
// the work; every function here is quick and safe on any thread.
#pragma once

#include <string>

namespace port
{
// The game, each frame: a menu is up in which saves may change (main, pause, load, save).
void SaveSyncOffer(bool abOffer);
// Whether the button shows, and its text: what it does, how far it is, then for a moment what came of it.
bool SaveSyncOffered();
std::string SaveSyncLabel();
// The button: starts a sync, unless one is running. akDevice: this device's name, shown on the computer.
void SaveSyncPress(const std::string& akDevice);
// Saves came in: the game's list of them is out of date until it calls SaveSyncListed.
bool SaveSyncArrived();
void SaveSyncListed();
}  // namespace port
