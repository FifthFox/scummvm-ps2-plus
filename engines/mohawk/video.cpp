/* ScummVM - Graphic Adventure Engine
 *
 * ScummVM is the legal property of its developers, whose names
 * are too numerous to list here. Please refer to the COPYRIGHT
 * file distributed with this source distribution.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301, USA.
 *
 */

#include "mohawk/mohawk.h"
#include "mohawk/resource.h"
#include "mohawk/video.h"

// ScummVM-PS2+: movie and card events in PROF.TXT (profiling builds only;
// PS2PROF_EVENT expands to nothing otherwise)
#ifdef __PLAYSTATION2__
#include "backends/platform/ps2/ps2prof.h"
#else
#define PS2PROF_EVENT(...) do {} while (0)
#endif

#include "common/algorithm.h"
#include "common/debug.h"
#include "common/events.h"
#include "common/textconsole.h"
#include "common/memstream.h"
#include "common/system.h"

#include "graphics/palette.h"
#include "graphics/surface.h"

#include "video/qt_decoder.h"


namespace Mohawk {

static const uint32 kSeparateFileSize = 1024 * 1024;
static const int kSeparateAudioDuration = 5000; // ms

VideoEntry::VideoEntry() : _video(0), _id(-1), _x(0), _y(0), _loop(false), _enabled(true), _decodeAhead(false), _pollAudio(0), _ownFile(0), _nextPicture(0), _nextPictureDue(0) {
#ifdef PS2PLUS_PROFILE
	_profFrames = _profLate50 = _profLate100 = _profWorst = _profWorstAt = 0;
#endif
}

VideoEntry::VideoEntry(Video::VideoDecoder *video, const Common::String &fileName) : _video(video), _fileName(fileName), _id(-1), _x(0), _y(0), _loop(false), _enabled(true), _decodeAhead(false), _pollAudio(0), _ownFile(0), _nextPicture(0), _nextPictureDue(0) {
#ifdef PS2PLUS_PROFILE
	_profFrames = _profLate50 = _profLate100 = _profWorst = _profWorstAt = 0;
#endif
}

VideoEntry::VideoEntry(Video::VideoDecoder *video, int id) : _video(video), _id(id), _x(0), _y(0), _loop(false), _enabled(true), _decodeAhead(false), _pollAudio(0), _ownFile(0), _nextPicture(0), _nextPictureDue(0) {
#ifdef PS2PLUS_PROFILE
	_profFrames = _profLate50 = _profLate100 = _profWorst = _profWorstAt = 0;
#endif
}

VideoEntry::~VideoEntry() {
	close();
}

void VideoEntry::close() {
#ifdef PS2PLUS_PROFILE
	if (_video && _profFrames >= 30)
		ps2profNote("video: %d %s: %u pictures, %u over 50 ms late, %u over 100 ms, worst %u ms at %u", _id, _fileName.c_str(),
		            _profFrames, _profLate50, _profLate100, _profWorst, _profWorstAt);
	_profFrames = _profLate50 = _profLate100 = _profWorst = _profWorstAt = 0;
#endif
	delete _video;
	_video = 0;
	_ownFile = 0;
	_pollAudio = 0;
	_nextPicture = 0;
}

bool VideoEntry::endOfVideo() const {
	return !isOpen() || (!_nextPicture && _video->endOfVideo());
}

int VideoEntry::getCurFrame() const {
	assert(_video);
	return _video->getCurFrame() - (_nextPicture ? 1 : 0);
}

uint32 VideoEntry::getFrameCount() const {
	assert(_video);
	return _video->getFrameCount();
}

uint32 VideoEntry::getTime() const {
	assert(_video);
	return _video->getTime();
}

Audio::Timestamp VideoEntry::getDuration() const {
	assert(_video);
	return _video->getDuration();
}

Common::Rational VideoEntry::getRate() const {
	assert(_video);
	return _video->getRate();
}

void VideoEntry::center() {
	assert(_video);
	_x = (g_system->getWidth() - _video->getWidth()) / 2;
	_y = (g_system->getHeight() - _video->getHeight()) / 2;
}

void VideoEntry::setBounds(const Audio::Timestamp &startTime, const Audio::Timestamp &endTime) {
	assert(_video);
	_start = startTime;
	_video->setEndTime(endTime);
	_nextPicture = 0;
	_video->seek(startTime);
}

void VideoEntry::seek(const Audio::Timestamp &time) {
	assert(_video);
	_nextPicture = 0;
	_video->seek(time);
}

void VideoEntry::setRate(const Common::Rational &rate) {
	assert(_video);
	_video->setRate(rate);
}

void VideoEntry::pause(bool isPaused) {
	assert(_video);
	_video->pauseVideo(isPaused);
}

void VideoEntry::start() {
	assert(_video);
	_video->start();
}

void VideoEntry::stop() {
	assert(_video);
	_video->stop();
}

bool VideoEntry::isPlaying() const {
	assert(_video);
	return _video->isPlaying();
}

int VideoEntry::getVolume() const {
	assert(_video);
	return _video->getVolume();
}

void VideoEntry::setVolume(int volume) {
	assert(_video);
	_video->setVolume(CLIP(volume, 0, 255));
}

VideoHandle::VideoHandle(VideoEntryPtr ptr) : _ptr(ptr) {
}

VideoHandle::VideoHandle(const VideoHandle &handle) : _ptr(handle._ptr) {
}

VideoManager::VideoManager(MohawkEngine* vm) : _vm(vm) {
	// Set dithering enabled, if required
	_enableDither = (_vm->getGameType() == GType_MYST || _vm->getGameType() == GType_MAKINGOF) && !(_vm->getFeatures() & GF_ME);
}

VideoManager::~VideoManager() {
	stopVideos();
}

void VideoManager::pauseVideos() {
	for (VideoList::iterator it = _videos.begin(); it != _videos.end(); it++)
		(*it)->pause(true);
}

void VideoManager::resumeVideos() {
	for (VideoList::iterator it = _videos.begin(); it != _videos.end(); it++)
		(*it)->pause(false);
}

void VideoManager::stopVideos() {
	PS2PROF_EVENT("video: stopVideos (%d open)", (int)_videos.size());
	for (VideoList::iterator it = _videos.begin(); it != _videos.end(); it++)
		(*it)->close();

	_videos.clear();
}

void VideoManager::playMovieBlocking(const Common::String &fileName, uint16 x, uint16 y, bool clearScreen) {
	VideoEntryPtr ptr = open(fileName);
	if (!ptr)
		return;

	ptr->moveTo(x, y);

	// Clear screen if requested
	if (clearScreen) {
		_vm->_system->fillScreen(_vm->_system->getScreenFormat().RGBToColor(0, 0, 0));
		_vm->_system->updateScreen();
	}

	ptr->start();
	waitUntilMovieEnds(VideoHandle(ptr));
}

void VideoManager::playMovieBlockingCentered(const Common::String &fileName, bool clearScreen) {
	VideoEntryPtr ptr = open(fileName);
	if (!ptr)
		return;

	// Clear screen if requested
	if (clearScreen) {
		_vm->_system->fillScreen(_vm->_system->getScreenFormat().RGBToColor(0, 0, 0));
		_vm->_system->updateScreen();
	}

	ptr->center();
	ptr->start();
	waitUntilMovieEnds(VideoHandle(ptr));
}

// ScummVMM: has the first picture and some of what follows ready before a movie
// starts; the sound would otherwise run ahead while the pictures catch up.
void VideoManager::prepareMovie(VideoEntryPtr entry) {
	if (!entry->_ownFile || entry->_nextPicture || entry->_video->isPlaying())
		return;

	const uint32 start0 = g_system->getMillis();
	const uint32 kept = entry->_ownFile->preloadEdits(300 * 1024);

	entry->_nextPicture = entry->_video->decodeNextFrame();
	entry->_nextPictureDue = 0;

	const uint32 start = g_system->getMillis();
	while (!entry->_ownFile->readAhead() && g_system->getMillis() - start < 300)
		g_system->delayMillis(10);
	PS2PROF_EVENT("video: %d prepared in %u ms, %u bytes kept", entry->_id, g_system->getMillis() - start0, kept);
}

void VideoManager::waitUntilMovieEnds(VideoHandle videoHandle) {
	if (!videoHandle)
		return;

	// Sanity check
	if (videoHandle._ptr->isLooping())
		error("Called waitUntilMovieEnds() on a looping video");

	bool continuePlaying = true;

	// ScummVMM: nothing else touches the movie in here, so its pictures can be
	// decoded early. A slow one (or a slow read) then does not hold it up.
	if (_vm->getGameType() == GType_RIVEN)
		videoHandle->_decodeAhead = true;

	while (!videoHandle->endOfVideo() && !_vm->shouldQuit() && continuePlaying) {
		if (updateMovies())
			_vm->_system->updateScreen();

		Common::Event event;
		while (_vm->_system->getEventManager()->pollEvent(event)) {
			switch (event.type) {
			case Common::EVENT_RTL:
			case Common::EVENT_QUIT:
				continuePlaying = false;
				break;
			case Common::EVENT_KEYDOWN:
				switch (event.kbd.keycode) {
				case Common::KEYCODE_SPACE:
					_vm->pauseGame();
					break;
				case Common::KEYCODE_ESCAPE:
					continuePlaying = false;
					_vm->doVideoTimer(videoHandle, true);
					break;
				default:
					break;
			}
			default:
				break;
			}
		}

		// Cut down on CPU usage
		_vm->_system->delayMillis(10);
	}

	// Ensure it's removed
	removeEntry(videoHandle._ptr);
}

void VideoManager::delayUntilMovieEnds(VideoHandle videoHandle) {
	// FIXME: Why is this separate from waitUntilMovieEnds?
	// It seems to only cut out the event loop (which is bad).

	if (!videoHandle)
		return;

	// Sanity check
	if (videoHandle._ptr->isLooping())
		error("Called delayUntilMovieEnds() on a looping video");

	while (!videoHandle->endOfVideo() && !_vm->shouldQuit()) {
		if (updateMovies())
			_vm->_system->updateScreen();

		// Cut down on CPU usage
		_vm->_system->delayMillis(10);
	}

	// Ensure it's removed
	removeEntry(videoHandle._ptr);
}

VideoHandle VideoManager::playMovie(const Common::String &fileName) {
	VideoEntryPtr ptr = open(fileName);
	if (!ptr) {
		PS2PROF_EVENT("video: playMovie %s FAILED to open", fileName.c_str());
		return VideoHandle();
	}

	ptr->start();
	PS2PROF_EVENT("video: playMovie %s frames=%u duration=%ums end=%d",
	              fileName.c_str(), ptr->getFrameCount(), ptr->getDuration().msecs(), (int)ptr->endOfVideo());
	return VideoHandle(ptr);
}

VideoHandle VideoManager::playMovie(uint16 id) {
	VideoEntryPtr ptr = open(id);
	if (!ptr)
		return VideoHandle();

	ptr->start();
	return VideoHandle(ptr);
}

bool VideoManager::updateMovies() {
	bool updateScreen = false;

	for (VideoList::iterator it = _videos.begin(); it != _videos.end(); ) {
		// Check of the video has reached the end
		if ((*it)->endOfVideo()) {
			if ((*it)->isLooping()) {
				// Seek back if looping
				(*it)->seek((*it)->getStart());
			} else {
				// Done; close and continue on
				PS2PROF_EVENT("video: ended %s at frame %d/%u time=%ums", (*it)->getFileName().c_str(),
				              (*it)->getCurFrame(), (*it)->getFrameCount(), (*it)->getTime());
				(*it)->close();
				it = _videos.erase(it);
				continue;
			}
		}

		Video::VideoDecoder *video = (*it)->_video;

#ifdef PS2PLUS_PROFILE
		// For the freeze screen only; writing it to the log would hold up the movie
		static uint32 lastNote = 0;
		if (g_system->getMillis() - lastNote >= 1000) {
			lastNote = g_system->getMillis();
			ps2freezeNote(Common::String::format("%u movie %s frame %d time %u next in %u", lastNote,
			              (*it)->getFileName().c_str(), video->getCurFrame(), video->getTime(), video->getTimeToNextFrame()).c_str());
			// A movie that hangs while the game runs on does go to the log
			static int lastFrame = -1, sameFrame = 0;
			sameFrame = (video->getCurFrame() == lastFrame) ? sameFrame + 1 : 0;
			lastFrame = video->getCurFrame();
			if (sameFrame == 10)
				PS2PROF_EVENT("video: %s stuck at frame %d/%u time=%u next in %u", (*it)->getFileName().c_str(),
				              lastFrame, video->getFrameCount(), video->getTime(), video->getTimeToNextFrame());
		}
#endif

		// Ignore paused videos
		if (video->isPaused()) {
			it++;
			continue;
		}

		// Check if we need to draw a frame
		if ((*it)->_nextPicture) {
			if (video->getTime() >= (*it)->_nextPictureDue && drawNextFrame(*it))
				updateScreen = true;
		} else if (video->needsUpdate()) {
			if (drawNextFrame(*it)) {
				updateScreen = true;
			}
		} else if ((*it)->_decodeAhead && !video->endOfVideo() && !(*it)->_nextPicture) {
			// ScummVMM: nothing to show yet, so get the next picture ready
			const uint32 due = video->getNextFrameStartTime();
			if (due > video->getTime()) {
				(*it)->_nextPicture = video->decodeNextFrame();
				(*it)->_nextPictureDue = due;
			}
		}

		if ((*it)->_pollAudio)
			(*it)->_pollAudio->pollAudio();

		if ((*it)->_decodeAhead && (*it)->_ownFile)
			(*it)->_ownFile->readAhead();

		// Check the video time
		_vm->doVideoTimer(VideoHandle(*it), false);

		// Remember to increase the iterator
		it++;
	}

	// Return true if we need to update the screen
	return updateScreen;
}

bool VideoManager::drawNextFrame(VideoEntryPtr videoEntry) {
	Video::VideoDecoder *video = videoEntry->_video;
#ifdef PS2PLUS_PROFILE
	const uint32 movieTime = video->getTime(), t0 = g_system->getMillis();
	const uint32 due = videoEntry->_nextPicture ? videoEntry->_nextPictureDue : video->getNextFrameStartTime();
	const uint32 late = movieTime > due ? movieTime - due : 0;
	static uint32 lastEnd = 0;
#endif
	const Graphics::Surface *frame = videoEntry->_nextPicture ? videoEntry->_nextPicture : video->decodeNextFrame();
	videoEntry->_nextPicture = 0;
#ifdef PS2PLUS_PROFILE
	{
		const uint32 t1 = g_system->getMillis(), total = late + (t1 - t0);
		videoEntry->_profFrames++;
		if (total > 50)
			videoEntry->_profLate50++;
		if (total > 100)
			videoEntry->_profLate100++;
		if (total > videoEntry->_profWorst) {
			videoEntry->_profWorst = total;
			videoEntry->_profWorstAt = movieTime;
		}
		if (total > 80)
			ps2profNote("video: %d picture %d at %u ms: due %u ms ago, made in %u ms, %u ms since the last one", videoEntry->_id,
			            video->getCurFrame(), movieTime, late, t1 - t0, t0 - lastEnd);
		lastEnd = t1;
	}
#endif

	if (!frame || !videoEntry->isEnabled()) {
		return false;
	}

	Graphics::Surface *convertedFrame = 0;
	Graphics::PixelFormat pixelFormat = _vm->_system->getScreenFormat();

	if (frame->format != pixelFormat) {
		// We don't support downconverting to 8bpp without having
		// support in the codec. Set _enableDither if shows up.
		if (pixelFormat.bytesPerPixel == 1) {
			warning("Cannot convert high color video frame to 8bpp");
			return false;
		}

		// Convert to the current screen format
		convertedFrame = frame->convertTo(pixelFormat, video->getPalette());
		frame = convertedFrame;
	} else if (pixelFormat.bytesPerPixel == 1 && video->hasDirtyPalette()) {
		// Set the palette when running in 8bpp mode only
		// Don't do this for Myst, which has its own per-stack handling
		if (_vm->getGameType() != GType_MYST)
			_vm->_system->getPaletteManager()->setPalette(video->getPalette(), 0, 256);
	}

	// Clip the video to make sure it stays on the screen (Myst does this a few times)
	Common::Rect targetRect = Common::Rect(video->getWidth(), video->getHeight());
	targetRect.translate(videoEntry->getX(), videoEntry->getY());

	Common::Rect frameRect = Common::Rect(video->getWidth(), video->getHeight());

	if (targetRect.left < 0) {
		frameRect.left -= targetRect.left;
		targetRect.left = 0;
	}

	if (targetRect.top < 0) {
		frameRect.top -= targetRect.top;
		targetRect.top = 0;
	}

	if (targetRect.right > _vm->_system->getWidth()) {
		frameRect.right -= targetRect.right - _vm->_system->getWidth();
		targetRect.right = _vm->_system->getWidth();
	}

	if (targetRect.bottom > _vm->_system->getHeight()) {
		frameRect.bottom -= targetRect.bottom - _vm->_system->getHeight();
		targetRect.bottom = _vm->_system->getHeight();
	}

	_vm->_system->copyRectToScreen(frame->getBasePtr(frameRect.left, frameRect.top), frame->pitch,
	                               targetRect.left, targetRect.top, targetRect.width(), targetRect.height());

	// Delete 8bpp conversion surface
	if (convertedFrame) {
		convertedFrame->free();
		delete convertedFrame;
	}

	// We've drawn something to the screen, make sure we update it
	return true;
}

void VideoManager::activateMLST(uint16 mlstId, uint16 card) {
	Common::SeekableReadStream *mlstStream = _vm->getResource(ID_MLST, card);
	uint16 recordCount = mlstStream->readUint16BE();

	for (uint16 i = 0; i < recordCount; i++) {
		MLSTRecord mlstRecord;
		mlstRecord.index = mlstStream->readUint16BE();
		mlstRecord.movieID = mlstStream->readUint16BE();
		mlstRecord.code = mlstStream->readUint16BE();
		mlstRecord.left = mlstStream->readUint16BE();
		mlstRecord.top = mlstStream->readUint16BE();

		for (byte j = 0; j < 2; j++)
			if (mlstStream->readUint16BE() != 0)
				warning("u0[%d] in MLST non-zero", j);

		if (mlstStream->readUint16BE() != 0xFFFF)
			warning("u0[2] in MLST not 0xFFFF");

		mlstRecord.loop = mlstStream->readUint16BE();
		mlstRecord.volume = mlstStream->readUint16BE();
		mlstRecord.u1 = mlstStream->readUint16BE();

		if (mlstRecord.u1 != 1)
			warning("mlstRecord.u1 not 1");

		// We've found a match, add it
		if (mlstRecord.index == mlstId) {
			// Make sure we don't have any duplicates
			for (uint32 j = 0; j < _mlstRecords.size(); j++)
				if (_mlstRecords[j].index == mlstRecord.index || _mlstRecords[j].code == mlstRecord.code) {
					_mlstRecords.remove_at(j);
					j--;
				}

			_mlstRecords.push_back(mlstRecord);
			break;
		}
	}

	delete mlstStream;
}

void VideoManager::clearMLST() {
	_mlstRecords.clear();
}

VideoHandle VideoManager::playMovieRiven(uint16 id) {
	for (uint16 i = 0; i < _mlstRecords.size(); i++) {
		if (_mlstRecords[i].code == id) {
			debug(1, "Play tMOV %d (non-blocking) at (%d, %d) %s, Volume = %d", _mlstRecords[i].movieID, _mlstRecords[i].left, _mlstRecords[i].top, _mlstRecords[i].loop != 0 ? "looping" : "non-looping", _mlstRecords[i].volume);

			VideoEntryPtr ptr = open(_mlstRecords[i].movieID);
			if (ptr) {
				ptr->moveTo(_mlstRecords[i].left, _mlstRecords[i].top);
				ptr->setLooping(_mlstRecords[i].loop != 0);
				ptr->setVolume(_mlstRecords[i].volume);
				ptr->start();
			}

			return VideoHandle(ptr);
		}
	}

	return VideoHandle();
}

void VideoManager::playMovieBlockingRiven(uint16 id) {
	for (uint16 i = 0; i < _mlstRecords.size(); i++) {
		if (_mlstRecords[i].code == id) {
			debug(1, "Play tMOV %d (blocking) at (%d, %d), Volume = %d", _mlstRecords[i].movieID, _mlstRecords[i].left, _mlstRecords[i].top, _mlstRecords[i].volume);
			VideoEntryPtr ptr = open(_mlstRecords[i].movieID);
			ptr->moveTo(_mlstRecords[i].left, _mlstRecords[i].top);
			ptr->setVolume(_mlstRecords[i].volume);
			prepareMovie(ptr);
			ptr->start();
			waitUntilMovieEnds(VideoHandle(ptr));
			return;
		}
	}
}

void VideoManager::stopMovieRiven(uint16 id) {
	debug(2, "Stopping movie %d", id);
	VideoHandle handle = findVideoHandleRiven(id);
	if (handle)
		removeEntry(handle._ptr);
}

void VideoManager::disableAllMovies() {
	debug(2, "Disabling all movies");
	for (VideoList::iterator it = _videos.begin(); it != _videos.end(); it++)
		(*it)->setEnabled(false);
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

VideoEntryPtr VideoManager::open(uint16 id) {
	// If this video is already playing, return that handle
	VideoHandle oldHandle = findVideoHandle(id);
	if (oldHandle._ptr)
		return oldHandle._ptr;

	// Otherwise, create a new entry
	Video::QuickTimeDecoder *video = new Video::QuickTimeDecoder();
	video->setChunkBeginOffset(_vm->getResourceOffset(ID_TMOV, id));
	// ScummVMM: two large movies can play at once (Rebel Age), so each reads
	// from the drive through its own file handle
	Common::SeekableReadStream *stream = _vm->openLongResource(ID_TMOV, id, kSeparateFileSize);
	Common::SeekableReadStream *movie = stream ? stream : _vm->getResource(ID_TMOV, id);
	// ... and small ones are loaded whole. Several of them at once (Boiler
	// Island) made the drive jump back and forth, and they fell behind.
	const bool inMemory = !stream && loadIntoMemory(movie);
	video->loadStream(movie);
	// ScummVMM: long movies get a file handle of their own for the sound
	if (!inMemory && video->getDuration().msecs() >= kSeparateAudioDuration)
		video->setAudioStream(_vm->openLongResource(ID_TMOV, id, 0));

	// Create the entry
	VideoEntryPtr entry(new VideoEntry(video, id));
	if (stream)
		entry->_ownFile = video;
	video->setAudioPolled(true);
	entry->_pollAudio = video;

	// Enable dither if necessary
	checkEnableDither(entry);

	// Add it to the video list
	_videos.push_back(entry);

	return entry;
}

VideoEntryPtr VideoManager::open(const Common::String &fileName) {
	// If this video is already playing, return that entry
	VideoHandle oldHandle = findVideoHandle(fileName);
	if (oldHandle._ptr)
		return oldHandle._ptr;

	// Otherwise, create a new entry
	Common::SeekableReadStream *stream = SearchMan.createReadStreamForMember(fileName);
	if (!stream)
		return VideoEntryPtr();

	Video::VideoDecoder *video = new Video::QuickTimeDecoder();
	if (!video->loadStream(stream)) {
		// FIXME: Better error handling
		delete video;
		return VideoEntryPtr();
	}

	// Create the entry
	VideoEntryPtr entry(new VideoEntry(video, fileName));

	// Enable dither if necessary
	checkEnableDither(entry);

	// Add it to the video list
	_videos.push_back(entry);

	return entry;
}

VideoHandle VideoManager::findVideoHandleRiven(uint16 id) {
	for (uint16 i = 0; i < _mlstRecords.size(); i++)
		if (_mlstRecords[i].code == id)
			for (VideoList::iterator it = _videos.begin(); it != _videos.end(); it++)
				if ((*it)->getID() == _mlstRecords[i].movieID)
					return VideoHandle(*it);

	return VideoHandle();
}

VideoHandle VideoManager::findVideoHandle(uint16 id) {
	if (id == 0)
		return VideoHandle();

	for (VideoList::iterator it = _videos.begin(); it != _videos.end(); it++)
		if ((*it)->getID() == id)
			return VideoHandle(*it);

	return VideoHandle();
}

VideoHandle VideoManager::findVideoHandle(const Common::String &fileName) {
	if (fileName.empty())
		return VideoHandle();

	for (VideoList::iterator it = _videos.begin(); it != _videos.end(); it++)
		if ((*it)->getFileName().equalsIgnoreCase(fileName))
			return VideoHandle(*it);

	return VideoHandle();
}

bool VideoManager::isVideoPlaying() {
	for (VideoList::iterator it = _videos.begin(); it != _videos.end(); it++)
		if (!(*it)->endOfVideo())
			return true;

	return false;
}

void VideoManager::drawVideoFrame(VideoHandle handle, const Audio::Timestamp &time) {
	assert(handle);
	handle->seek(time);
	drawNextFrame(handle._ptr);
	handle->stop();
}

VideoManager::VideoList::iterator VideoManager::findEntry(VideoEntryPtr ptr) {
	return Common::find(_videos.begin(), _videos.end(), ptr);
}

void VideoManager::removeEntry(VideoEntryPtr ptr) {
	VideoManager::VideoList::iterator it = findEntry(ptr);
	if (it != _videos.end())
		_videos.erase(it);
}

void VideoManager::checkEnableDither(VideoEntryPtr &entry) {
	// If we're not dithering, bail out
	if (!_enableDither)
		return;

	// ScummVM-PS2+: video dithering (VideoDecoder::setDitheringPalette) is
	// not in the 1.7.0 video library yet, so 8-bit Myst cannot play its
	// 16-bit videos. MystGraphics refuses original Myst before this point.

	if (entry->_video->getPixelFormat().bytesPerPixel != 1) {
		if (entry->getFileName().empty())
			error("Failed to set dither for video tMOV %d", entry->getID());
		else
			error("Failed to set dither for video %s", entry->getFileName().c_str());
	}
}

} // End of namespace Mohawk
