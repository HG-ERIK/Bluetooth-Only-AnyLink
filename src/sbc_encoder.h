#pragma once

#include "bt_chipset_db.h"

class SbcEncoder {
public:
    SbcEncoder();

    void Configure(int sampleRateHz, u8 bitpool, bool jointStereo);
    void Reset();

    u16  GetFrameBytes() const { return m_frameBytes; }
    u8   GetBitpool() const { return m_bitpool; }
    int  GetSampleRate() const { return m_sampleRate; }
    bool IsJointStereo() const { return m_jointStereo; }

    u16 EncodeFrameFromPcm16(const short* pcmStereo16, u8* outFrame, u16 outCap);

private:
    int   m_sampleRate;
    u8    m_bitpool;
    bool  m_jointStereo;
    u16   m_frameBytes;
    float m_x[2][160];
    int   m_xPos[2];
};
