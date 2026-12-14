#include "campacket.h"

#include <algorithm>
#include <cstring>

namespace CamPacket {

namespace {

const uint8_t FlagKey = 0x01;

void put16(char* at, uint16_t value)
{
    at[0] = (char)(value & 0xff);
    at[1] = (char)(value >> 8);
}

void put32(char* at, uint32_t value)
{
    put16(at, (uint16_t)(value & 0xffff));
    put16(at + 2, (uint16_t)(value >> 16));
}

}

int pieceCount(size_t length)
{
    if (length == 0 || length > MaxFrame) {
        return 0;
    }
    return (int)((length + MaxPiece - 1) / MaxPiece);
}

bool cut(int codec, uint32_t frameNumber, uint32_t timestampMs, bool key, const uint8_t* data, size_t length,
         const std::function<bool(const char* packet, int packetLength)>& piece)
{
    int count = pieceCount(length);
    if (data == nullptr || count == 0 || !piece || codec < 1 || codec > 255) {
        return false;
    }

    char packet[MaxPacket];
    for (int index = 0; index < count; index++) {
        size_t from = (size_t)index * MaxPiece;
        int pieceLength = (int)std::min<size_t>(MaxPiece, length - from);

        put32(packet, frameNumber);
        put32(packet + 4, timestampMs);
        put16(packet + 8, (uint16_t)index);
        put16(packet + 10, (uint16_t)count);
        packet[12] = (char)(key ? FlagKey : 0);
        packet[13] = (char)codec;
        put16(packet + 14, 0);
        memcpy(packet + HeaderLength, data + from, (size_t)pieceLength);

        if (!piece(packet, HeaderLength + pieceLength)) {
            return false;
        }
    }
    return true;
}

}
