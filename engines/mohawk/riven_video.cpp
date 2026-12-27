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

#include "mohawk/riven_video.h"

#include "mohawk/cursors.h"
#include "mohawk/resource.h"
#include "mohawk/riven.h"
#include "mohawk/riven_graphics.h"
#include "mohawk/riven_scripts.h"
#include "mohawk/riven_stack.h"

#include "common/memstream.h"
#include "common/system.h"

#include "graphics/surface.h"

#include "video/qt_decoder.h"

// ScummVMM: movie notes in PROF.TXT (profiling builds only)
#ifdef __PLAYSTATION2__
#include "backends/platform/ps2/ps2prof.h"
#else
#define PS2PROF_EVENT(...) do {} while (0)
#endif

namespace Mohawk {

static const uint32 kSeparateFileSize = 1024 * 1024;
static const uint32 kSeparateAudioDuration = 5000; // ms

RivenVideo::RivenVideo(MohawkEngine_Riven *vm, uint16 code) :
		_vm(vm),
		_id(0),
		_slot(code),
		_x(0),
		_y(0),
		_loop(false),
		_enabled(false),
		_video(nullptr),
		_playing(false),
		_pending(false),
		_volume(255),
		_ownFile(false),
		_decodeAhead(false),
		_nextPicture(nullptr),
		_nextPictureDue(0) {
#ifdef PS2PLUS_PROFILE
	_profFrames = _profLate50 = _profLate100 = _profWorst = _profWorstAt = 0;
#endif
}

RivenVideo::~RivenVideo() {
	close();
}

// Replaces the stream by a copy in memory if it is small and memory is not short
static bool loadIntoMemory(Common::SeekableReadStream *&stream) {
	const uint32 kMaxSize = 128 * 1024, kKeepFree = 768 * 1024;
	const uint32 size = stream->size();
	if (size == 0 || size > kMaxSize)
		return false;

	void *test = malloc(size + kKeepFree);
	if (!test)
		return false;
	free(test);

	byte *data = (byte *)malloc(size);
	if (!data)
		return false;
	if (stream->read(data, size) != size) {
		free(data);
		stream->clearErr();
		stream->seek(0);
		return false;
	}

	delete stream;
	stream = new Common::MemoryReadStream(data, size, DisposeAfterUse::YES);
	return true;
}

void RivenVideo::load(uint16 id) {
	if (id == _id && (_video || _pending)) {
		return;
	}

	close();

	// ScummVMM: a card sets up all of its movies (8 in the opening), and each
	// takes up to 2 MB once it is open
	_id = id;
	_pending = true;
}

void RivenVideo::open() {
	const uint16 id = _id;

	_pending = false;
	if (!_vm->hasResource(ID_TMOV, id)) {
		warning("No movie in slot %d (%d)", _slot, id);
		return;
	}
	_video = new Video::QuickTimeDecoder();
	_video->setChunkBeginOffset(_vm->getResourceOffset(ID_TMOV, id));

	// ScummVMM: two large movies can play at once (Rebel Age), so each reads
	// from the drive through its own file handle ...
	Common::SeekableReadStream *movie = _vm->openLongResource(ID_TMOV, id, kSeparateFileSize);
	_ownFile = movie != nullptr;
	if (!movie)
		movie = _vm->getResource(ID_TMOV, id);

	// ... and small ones are loaded whole. Several of them at once (Boiler
	// Island) made the drive jump back and forth, and they fell behind.
	const bool inMemory = !_ownFile && loadIntoMemory(movie);
	if (!_video->loadStream(movie)) {
		warning("Could not load movie %d", id);
		delete _video;
		_video = nullptr;
		_ownFile = false;
		return;
	}

	// long movies get a file handle of their own for the sound
	if (!inMemory && _video->getDuration().msecs() >= (int)kSeparateAudioDuration)
		_video->setAudioStream(_vm->openLongResource(ID_TMOV, id, 0));
	_video->setAudioPolled(true);
	_video->setVolume(_volume);
}

// ScummVMM: has the first picture and some of what follows ready before a movie
// starts; the sound would otherwise run ahead while the pictures catch up.
void RivenVideo::prepare() {
	if (!_ownFile || !_video || _nextPicture || _video->isPlaying())
		return;

	const uint32 start0 = g_system->getMillis();
	const uint32 kept = _video->preloadEdits(300 * 1024);

	_nextPicture = _video->decodeNextFrame();
	_nextPictureDue = 0;

	const uint32 start = g_system->getMillis();
	while (!_video->readAhead() && g_system->getMillis() - start < 300)
		g_system->delayMillis(10);
	PS2PROF_EVENT("video: %d prepared in %u ms, %u bytes kept", _id, g_system->getMillis() - start0, kept);
	(void)start0; (void)kept;
}

void RivenVideo::updateBuffers() {
	if (!_video || !_video->isPlaying() || _video->isPaused())
		return;

	_video->pollAudio();

	if (!_decodeAhead)
		return;

	// nothing to show yet, so get the next picture ready
	if (!_nextPicture && !_video->endOfVideo() && !_video->needsUpdate()) {
		const uint32 due = _video->getNextFrameStartTime();
		if (due > _video->getTime()) {
			_nextPicture = _video->decodeNextFrame();
			_nextPictureDue = due;
		}
	}

	if (_ownFile)
		_video->readAhead();
}

void RivenVideo::close() {
	stop();

#ifdef PS2PLUS_PROFILE
	if (_video && _profFrames >= 30)
		ps2profNote("video: %d: %u pictures, %u over 50 ms late, %u over 100 ms, worst %u ms at %u", _id,
		            _profFrames, _profLate50, _profLate100, _profWorst, _profWorstAt);
	_profFrames = _profLate50 = _profLate100 = _profWorst = _profWorstAt = 0;
#endif
	delete _video;
	_video = nullptr;
	_ownFile = false;
	_pending = false;
}

bool RivenVideo::endOfVideo() const {
	if (_pending)
		return false;
	return !_video || (!_nextPicture && _video->endOfVideo());
}

int RivenVideo::getCurFrame() const {
	ensureOpen();
	if (!_video)
		return 0;
	return _video->getCurFrame() - (_nextPicture ? 1 : 0);
}

uint32 RivenVideo::getFrameCount() const {
	ensureOpen();
	if (!_video)
		return 0;
	return _video->getFrameCount();
}

uint32 RivenVideo::getTime() const {
	ensureOpen();
	if (!_video)
		return 0;
	return _video->getTime();
}

uint32 RivenVideo::getDuration() const {
	ensureOpen();
	if (!_video)
		return 0;
	return _video->getDuration().msecs();
}

void RivenVideo::seek(uint32 time) {
	if (!_video && time == 0)
		return; // starts there anyway
	ensureOpen();
	if (!_video)
		return;
	_nextPicture = nullptr;

	if (time == 0) {
		// Fast path
		_video->rewind();
	} else {
		_video->seek(Audio::Timestamp(0, time, 600));
	}
}

void RivenVideo::pause(bool isPaused) {
	if (_video) {
		_video->pauseVideo(isPaused);
	}
}

void RivenVideo::stop() {
	if (_video) {
		_video->stop();
	}
	_nextPicture = nullptr;
	_playing = false;
}

bool RivenVideo::isPlaying() const {
	return _playing;
}

void RivenVideo::setVolume(int volume) {
	_volume = CLIP(volume, 0, 255);
	if (_video)
		_video->setVolume(_volume);
}

RivenVideoManager::RivenVideoManager(MohawkEngine_Riven *vm) : _vm(vm) {
}

RivenVideoManager::~RivenVideoManager() {
	removeVideos();
}

void RivenVideoManager::pauseVideos() {
	for (VideoList::iterator it = _videos.begin(); it != _videos.end(); it++)
		(*it)->pause(true);
}

void RivenVideoManager::resumeVideos() {
	for (VideoList::iterator it = _videos.begin(); it != _videos.end(); it++)
		(*it)->pause(false);
}

void RivenVideoManager::closeVideos() {
	for (VideoList::iterator it = _videos.begin(); it != _videos.end(); it++) {
		(*it)->close();
	}
}

void RivenVideoManager::removeVideos() {
	for (VideoList::iterator it = _videos.begin(); it != _videos.end(); it++) {
		delete *it;
	}

	_videos.clear();
}

bool RivenVideoManager::isPlayingOnce() const {
	for (VideoList::const_iterator it = _videos.begin(); it != _videos.end(); it++)
		if ((*it)->isPlaying() && !(*it)->isLooping() && !(*it)->endOfVideo())
			return true;

	return false;
}

bool RivenVideoManager::updateMovies() {
	bool drawn = false;

	for (VideoList::iterator it = _videos.begin(); it != _videos.end(); it++) {
		RivenVideo *video = *it;
		// Check of the video has reached the end
		if (video->endOfVideo()) {
			if (video->isPlaying() && video->isLooping()) {
				// Seek back if looping
				video->seek(0);
			} else {
				continue;
			}
		}

		// Check if we need to draw a frame
		if (video->needsUpdate()) {
			video->drawNextFrame();
			drawn = true;
		}
		video->updateBuffers();
	}

	return drawn;
}

void RivenVideo::drawNextFrame() {
#ifdef PS2PLUS_PROFILE
	const uint32 movieTime = _video->getTime(), t0 = g_system->getMillis();
	const uint32 due = _nextPicture ? _nextPictureDue : _video->getNextFrameStartTime();
	const uint32 late = movieTime > due ? movieTime - due : 0;
	static uint32 lastEnd = 0;
#endif
	const Graphics::Surface *frame = _nextPicture ? _nextPicture : _video->decodeNextFrame();
	_nextPicture = nullptr;
#ifdef PS2PLUS_PROFILE
	{
		const uint32 t1 = g_system->getMillis(), total = late + (t1 - t0);
		_profFrames++;
		if (total > 50)
			_profLate50++;
		if (total > 100)
			_profLate100++;
		if (total > _profWorst) {
			_profWorst = total;
			_profWorstAt = movieTime;
		}
		if (total > 80)
			ps2profNote("video: %d picture %d at %u ms: due %u ms ago, made in %u ms, %u ms since the last one", _id,
			            _video->getCurFrame(), movieTime, late, t1 - t0, t0 - lastEnd);
		lastEnd = t1;
	}
#endif

	if (!frame || !isEnabled()) {
		return;
	}

	Graphics::Surface *convertedFrame = nullptr;
	Graphics::PixelFormat pixelFormat = g_system->getScreenFormat();

	if (frame->format != pixelFormat) {
		// Convert to the current screen format
		convertedFrame = frame->convertTo(pixelFormat, _video->getPalette());
		frame = convertedFrame;
	}

	g_system->copyRectToScreen(frame->getPixels(), frame->pitch,
	                               _x, _y, _video->getWidth(), _video->getHeight());

	// Delete 8bpp conversion surface
	if (convertedFrame) {
		convertedFrame->free();
		delete convertedFrame;
	}
}

bool RivenVideo::needsUpdate() const {
	if (!_video || !_video->isPlaying() || _video->isPaused())
		return false;
	if (_nextPicture)
		return _video->getTime() >= _nextPictureDue;
	return _video->needsUpdate();
}

void RivenVideo::playBlocking(int32 endTime) {
	_vm->_cursor->hideCursor();

	if (!_playing) {
		ensureOpen();
		prepare();
		play();
	}
	if (!_video) {
		_vm->_cursor->showCursor();
		return;
	}

	// Sanity check
	if (isLooping())
		error("Called playBlocking() on a looping video");

	bool playTillEnd;
	if (endTime == -1) {
		playTillEnd = true;
	} else {
		playTillEnd = false;
		_video->setEndTime(Audio::Timestamp(0, endTime, 600));
	}

	if (playTillEnd) {
		enable();
	}

	// ScummVMM: nothing else touches the movie in here, so its pictures can be
	// decoded early. A slow one (or a slow read) then does not hold it up.
	_decodeAhead = playTillEnd;
	_vm->_inMovie = playTillEnd;

	bool continuePlaying = true;
	while (!endOfVideo() && !_vm->hasGameEnded() && continuePlaying) {
		// Draw a frame
		_vm->doFrame();

		// Handle skipping
		if (playTillEnd && _vm->getStack()->getAction() == kRivenActionSkip) {
			continuePlaying = false;

			// Seek to the last frame
			_nextPicture = nullptr;
			if (_video)
				_video->seek(_video->getDuration().addMsecs(-1));

			_vm->getStack()->mouseForceUp();
			_vm->getStack()->resetAction();
		}
	}

	_decodeAhead = false;
	_vm->_inMovie = false;

	// Execute the stored opcode
	uint16 storedOpcodeMovieSlot = _vm->_scriptMan->getStoredMovieOpcodeSlot();
	uint32 storedOpcodeTime = _vm->_scriptMan->getStoredMovieOpcodeTime();
	if (_slot == storedOpcodeMovieSlot && getTime() >= storedOpcodeTime) { // CHECKME: Suspicious use of time units
		_vm->_scriptMan->runStoredMovieOpcode();
	}

	if (playTillEnd) {
		disable();
		// ScummVMM: give the memory back, ready to be played again
		close();
		_pending = true;
	}

	_vm->_cursor->showCursor();
}

void RivenVideo::play() {
	ensureOpen();
	if (!_video)
		return;

	if (endOfVideo()) {
		_video->rewind();
	}

	_video->start();
	_playing = true;
}

void RivenVideo::enable() {
	_enabled = true;
}

void RivenVideo::disable() {
	if (needsUpdate()) {
		drawNextFrame();
	}

	if (_video) {
		Common::Rect targetRect = Common::Rect(_video->getWidth(), _video->getHeight());
		targetRect.translate(_x, _y);

		_vm->_gfx->copySystemRectToScreen(targetRect);
	}

	_enabled = false;
}

void RivenVideoManager::disableAllMovies() {
	debug(2, "Disabling all movies");
	for (VideoList::iterator it = _videos.begin(); it != _videos.end(); it++)
		(*it)->disable();
}

RivenVideo *RivenVideoManager::openSlot(uint16 slot) {
	// If this video is already playing, return that handle
	RivenVideo *oldHandle = getSlot(slot);
	if (oldHandle)
		return oldHandle;

	// Create the video
	RivenVideo *video = new RivenVideo(_vm, slot);

	// Add it to the video list
	_videos.push_back(video);

	return video;
}

RivenVideo *RivenVideoManager::getSlot(uint16 slot) {
	for (VideoList::iterator it = _videos.begin(); it != _videos.end(); it++)
		if ((*it)->getSlot() == slot)
			return *it;

	return nullptr;
}

} // End of namespace Mohawk
