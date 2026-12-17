/* ScummVM - Graphic Adventure Engine
 *
 * ScummVM is the legal property of its developers, whose names
 * are too numerous to list here. Please refer to the COPYRIGHT
 * file distributed with this source distribution.
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 *
 */

/*
 * ScummVM-PS2+: no-op stand-in for digital iMUSE. Rebel Assault 1 & 2 do not
 * use iMUSE (the SMUSH player is always created with a null IMuseDigital), so
 * none of these methods is ever called; they exist so smush_player.cpp builds
 * unchanged.
 */

#ifndef REBEL_IMUSE_DIGI_DIMUSE_ENGINE_H
#define REBEL_IMUSE_DIGI_DIMUSE_ENGINE_H

#include "common/scummsys.h"

namespace Rebel {

class SmushPlayer;

enum {
	DIMUSE_SMUSH_SOUNDID = 12345678,
	DIMUSE_BUFFER_SPEECH = 1,
	DIMUSE_BUFFER_MUSIC = 2,
	DIMUSE_BUFFER_SFX = 3,
	DIMUSE_P_GROUP = 0x400,
	DIMUSE_P_VOLUME = 0x600,
	DIMUSE_P_SND_TRACK_NUM = 0x1800,
	DIMUSE_P_SND_HAS_STREAM = 0x1900,
	DIMUSE_P_STREAM_BUFID = 0x1A00,
	DIMUSE_GROUP_SFX = 1,
	DIMUSE_GROUP_SPEECH = 2,
	DIMUSE_GROUP_MUSIC = 3
};

class IMuseDigital {
public:
	int diMUSEFeedStream(int, uint8 *, int32, int) { return 0; }
	int diMUSEGetNextSound(int) { return 0; }
	int diMUSEGetParam(int, int) { return 0; }
	int diMUSESetParam(int, int, int) { return 0; }
	int diMUSEStartStream(int, int, int) { return 0; }
	int diMUSESwitchStream(int, int, int, int, int) { return 0; }
	void fillStreamsWhileMusicCritical(int) {}
	void floodMusicBuffer() {}
	void flushTracks() {}
	int getFeedSize() { return 0; }
	int getSampleRate() { return 22050; }
	bool isFTSoundEngine() { return false; }
	void receiveAudioFromSMUSH(uint8 *, int32, int32, int32, int32, int32, bool) {}
	void setSmushPlayer(SmushPlayer *) {}
	void stopSMUSHAudio() {}
};

} // End of namespace Rebel

#endif
