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

#include "image/codecs/cinepak.h"

#include "common/debug.h"
#include "common/endian.h"
#include "common/stream.h"
#include "common/system.h"
#include "common/textconsole.h"
#include "common/util.h"

#include "graphics/surface.h"

// Code here partially based off of ffmpeg ;)

namespace Image {

CinepakDecoder::CinepakDecoder(int bitsPerPixel) : Codec() {
	_curFrame.surface = NULL;
	_curFrame.strips = NULL;
	_y = 0;
	_chunkBuf = NULL;
	_chunkBufSize = 0;

	if (bitsPerPixel == 8)
		_pixelFormat = Graphics::PixelFormat::createFormatCLUT8();
	else
		_pixelFormat = g_system->getScreenFormat();

	// Create a lookup for the clip function
	// This dramatically improves the performance of the color conversion
	_clipTableBuf = new byte[1024];

	for (uint i = 0; i < 1024; i++) {
		if (i <= 512)
			_clipTableBuf[i] = 0;
		else if (i >= 768)
			_clipTableBuf[i] = 255;
		else
			_clipTableBuf[i] = i - 512;
	}

	_clipTable = _clipTableBuf + 512;
}

CinepakDecoder::~CinepakDecoder() {
	if (_curFrame.surface) {
		_curFrame.surface->free();
		delete _curFrame.surface;
	}

	delete[] _curFrame.strips;
	delete[] _clipTableBuf;
	delete[] _chunkBuf;
}

const Graphics::Surface *CinepakDecoder::decodeFrame(Common::SeekableReadStream &stream) {
	_curFrame.flags = stream.readByte();
	_curFrame.length = (stream.readByte() << 16);
	_curFrame.length |= stream.readUint16BE();
	_curFrame.width = stream.readUint16BE();
	_curFrame.height = stream.readUint16BE();
	_curFrame.stripCount = stream.readUint16BE();

	if (_curFrame.strips == NULL) {
		_curFrame.strips = new CinepakStrip[_curFrame.stripCount];
		for (uint16 i = 0; i < _curFrame.stripCount; i++) {
			memset(_curFrame.strips[i].v1_codebook, 0, sizeof(_curFrame.strips[i].v1_codebook));
			memset(_curFrame.strips[i].v4_codebook, 0, sizeof(_curFrame.strips[i].v4_codebook));
			for (uint16 j = 0; j < 256; j++) {
				convertCodebook(_curFrame.strips[i].v1_codebook[j]);
				convertCodebook(_curFrame.strips[i].v4_codebook[j]);
			}
		}
	}

	debug(4, "Cinepak Frame: Width = %d, Height = %d, Strip Count = %d", _curFrame.width, _curFrame.height, _curFrame.stripCount);

	// Borrowed from FFMPEG. This should cut out the extra data Cinepak for Sega has (which is useless).
	// The theory behind this is that this is here to confuse standard Cinepak decoders. But, we won't let that happen! ;)
	if (_curFrame.length != (uint32)stream.size()) {
		if (stream.readUint16BE() == 0xFE00)
			stream.readUint32BE();
		else if ((stream.size() % _curFrame.length) == 0)
			stream.seek(-2, SEEK_CUR);
	}

	if (!_curFrame.surface) {
		_curFrame.surface = new Graphics::Surface();
		_curFrame.surface->create(_curFrame.width, _curFrame.height, _pixelFormat);
	}

	// Reset the y variable.
	_y = 0;

	for (uint16 i = 0; i < _curFrame.stripCount; i++) {
		if (i > 0 && !(_curFrame.flags & 1)) { // Use codebooks from last strip
			for (uint16 j = 0; j < 256; j++) {
				_curFrame.strips[i].v1_codebook[j] = _curFrame.strips[i - 1].v1_codebook[j];
				_curFrame.strips[i].v4_codebook[j] = _curFrame.strips[i - 1].v4_codebook[j];
			}
		}

		_curFrame.strips[i].id = stream.readUint16BE();
		_curFrame.strips[i].length = stream.readUint16BE() - 12; // Subtract the 12 byte header
		_curFrame.strips[i].rect.top = _y; stream.readUint16BE(); // Ignore, substitute with our own.
		_curFrame.strips[i].rect.left = 0; stream.readUint16BE(); // Ignore, substitute with our own
		_curFrame.strips[i].rect.bottom = _y + stream.readUint16BE();
		_curFrame.strips[i].rect.right = _curFrame.width; stream.readUint16BE(); // Ignore, substitute with our own

		// Sanity check. Because Cinepak is based on 4x4 blocks, the width and height of each strip needs to be divisible by 4.
		assert(!(_curFrame.strips[i].rect.width() % 4) && !(_curFrame.strips[i].rect.height() % 4));

		uint32 pos = stream.pos();

		while ((uint32)stream.pos() < (pos + _curFrame.strips[i].length) && !stream.eos()) {
			byte chunkID = stream.readByte();

			if (stream.eos())
				break;

			// Chunk Size is 24-bit, ignore the first 4 bytes
			uint32 chunkSize = stream.readByte() << 16;
			chunkSize += stream.readUint16BE() - 4;

			int32 startPos = stream.pos();

			switch (chunkID) {
			case 0x20:
			case 0x21:
			case 0x24:
			case 0x25:
				loadCodebook(stream, i, 4, chunkID, chunkSize);
				break;
			case 0x22:
			case 0x23:
			case 0x26:
			case 0x27:
				loadCodebook(stream, i, 1, chunkID, chunkSize);
				break;
			case 0x30:
			case 0x31:
			case 0x32:
				decodeVectors(stream, i, chunkID, chunkSize);
				break;
			default:
				warning("Unknown Cinepak chunk ID %02x", chunkID);
				return _curFrame.surface;
			}

			if (stream.pos() != startPos + (int32)chunkSize)
				stream.seek(startPos + chunkSize);
		}

		_y = _curFrame.strips[i].rect.bottom;
	}

	return _curFrame.surface;
}

void CinepakDecoder::loadCodebook(Common::SeekableReadStream &stream, uint16 strip, byte codebookType, byte chunkID, uint32 chunkSize) {
	CinepakCodebook *codebook = (codebookType == 1) ? _curFrame.strips[strip].v1_codebook : _curFrame.strips[strip].v4_codebook;

	int32 startPos = stream.pos();
	uint32 flag = 0, mask = 0;

	for (uint16 i = 0; i < 256; i++) {
		if ((chunkID & 0x01) && !(mask >>= 1)) {
			if ((stream.pos() - startPos + 4) > (int32)chunkSize)
				break;

			flag  = stream.readUint32BE();
			mask  = 0x80000000;
		}

		if (!(chunkID & 0x01) || (flag & mask)) {
			byte n = (chunkID & 0x04) ? 4 : 6;
			if ((stream.pos() - startPos + n) > (int32)chunkSize)
				break;

			for (byte j = 0; j < 4; j++)
				codebook[i].y[j] = stream.readByte();

			if (n == 6) {
				codebook[i].u = stream.readSByte();
				codebook[i].v = stream.readSByte();
			} else {
				// This codebook type indicates either greyscale or
				// palettized video. For greyscale, default us to
				// 0 for both u and v.
				codebook[i].u = 0;
				codebook[i].v = 0;
			}

			convertCodebook(codebook[i]);
		}
	}
}

// ScummVMM: the colours are worked out here, once for each codebook entry,
// instead of for every pixel drawn with it.
void CinepakDecoder::convertCodebook(CinepakCodebook &codebook) {
	for (byte i = 0; i < 4; i++) {
		const int lum = codebook.y[i];

		if (_pixelFormat.bytesPerPixel == 1) {
			codebook.color[i] = lum;
		} else {
			const byte r = _clipTable[lum + (codebook.v << 1)];
			const byte g = _clipTable[lum - (codebook.u >> 1) - codebook.v];
			const byte b = _clipTable[lum + (codebook.u << 1)];
			codebook.color[i] = _pixelFormat.RGBToColor(r, g, b);
		}
	}
}

void CinepakDecoder::decodeVectors(Common::SeekableReadStream &stream, uint16 strip, byte chunkID, uint32 chunkSize) {
	// Read the chunk in one go: a call for every byte took much of the time
	if (chunkSize > (uint32)(stream.size() - stream.pos()))
		chunkSize = stream.size() - stream.pos();

	if (chunkSize > _chunkBufSize) {
		delete[] _chunkBuf;
		_chunkBuf = new byte[chunkSize];
		_chunkBufSize = chunkSize;
	}

	const uint32 size = stream.read(_chunkBuf, chunkSize);

	if (_pixelFormat.bytesPerPixel == 1)
		decodeVectorsTmpl<byte>(_chunkBuf, size, strip, chunkID);
	else if (_pixelFormat.bytesPerPixel == 2)
		decodeVectorsTmpl<uint16>(_chunkBuf, size, strip, chunkID);
	else
		decodeVectorsTmpl<uint32>(_chunkBuf, size, strip, chunkID);
}

template<typename PixelInt>
void CinepakDecoder::decodeVectorsTmpl(const byte *src, uint32 size, uint16 strip, byte chunkID) {
	const CinepakStrip &s = _curFrame.strips[strip];
	const byte *const end = src + size;
	const uint32 width = _curFrame.width;
	uint32 flag = 0, mask = 0;

	for (uint16 y = s.rect.top; y < s.rect.bottom; y += 4) {
		PixelInt *row0 = (PixelInt *)_curFrame.surface->getPixels() + s.rect.left + y * width;

		for (uint16 x = s.rect.left; x < s.rect.right; x += 4, row0 += 4) {
			if ((chunkID & 0x01) && !(mask >>= 1)) {
				if (end - src < 4)
					return;

				flag = READ_BE_UINT32(src);
				src += 4;
				mask = 0x80000000;
			}

			if (!(chunkID & 0x01) || (flag & mask)) {
				if (!(chunkID & 0x02) && !(mask >>= 1)) {
					if (end - src < 4)
						return;

					flag = READ_BE_UINT32(src);
					src += 4;
					mask = 0x80000000;
				}

				PixelInt *row1 = row0 + width, *row2 = row1 + width, *row3 = row2 + width;

				if ((chunkID & 0x02) || (~flag & mask)) {
					if (end - src < 1)
						return;

					// One entry, each of its pixels enlarged to 2x2
					const uint32 *color = s.v1_codebook[*src++].color;
					PixelInt a = color[0], b = color[1];
					row0[0] = row0[1] = row1[0] = row1[1] = a;
					row0[2] = row0[3] = row1[2] = row1[3] = b;
					a = color[2];
					b = color[3];
					row2[0] = row2[1] = row3[0] = row3[1] = a;
					row2[2] = row2[3] = row3[2] = row3[3] = b;
				} else if (flag & mask) {
					if (end - src < 4)
						return;

					// Four entries, one for each 2x2 pixels
					const uint32 *color = s.v4_codebook[src[0]].color;
					row0[0] = color[0];
					row0[1] = color[1];
					row1[0] = color[2];
					row1[1] = color[3];
					color = s.v4_codebook[src[1]].color;
					row0[2] = color[0];
					row0[3] = color[1];
					row1[2] = color[2];
					row1[3] = color[3];
					color = s.v4_codebook[src[2]].color;
					row2[0] = color[0];
					row2[1] = color[1];
					row3[0] = color[2];
					row3[1] = color[3];
					color = s.v4_codebook[src[3]].color;
					row2[2] = color[0];
					row2[3] = color[1];
					row3[2] = color[2];
					row3[3] = color[3];
					src += 4;
				}
			}
		}
	}
}

} // End of namespace Image
