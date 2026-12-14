#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>

// Cuts a compressed frame of the camera into the pieces the host takes, see
// LiSendCameraData() for what a piece is.
namespace CamPacket {

const int HeaderLength = 16;
const int MaxPiece = 768;
const int MaxPieces = 512;
const int MaxPacket = HeaderLength + MaxPiece;
// The longest frame that can be sent
const size_t MaxFrame = (size_t)MaxPiece * MaxPieces;

// How many pieces a frame of this length takes; 0 for a frame that cannot be sent
int pieceCount(size_t length);

// Gives the pieces one after the other, each with its header, to the function. The function
// says false to stop. False: the frame cannot be sent, or the function stopped it
// The codec is the number of how the frame is compressed, LI_CAMERA_CODEC_*
bool cut(int codec, uint32_t frameNumber, uint32_t timestampMs, bool key, const uint8_t* data, size_t length,
         const std::function<bool(const char* packet, int packetLength)>& piece);

}
