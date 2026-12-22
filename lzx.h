// LZX decoder for the compressed images inside xex files (one 0x8000-byte frame per chunk, state kept across chunks).
#pragma once

#define LZX_MAX_MAIN 656            // 256 + 50 position slots * 8
#define LZX_MAX_LEN  250
#define LZX_FAST     10

struct LzxHuff {
    unsigned short fast[1 << LZX_FAST];   // (sym << 4) | len, 0 = longer code
    unsigned short first[17], count[17], offs[17];
    unsigned short sym[LZX_MAX_MAIN];
};

struct LzxCtx {
    unsigned char* win;             // window, winSize bytes (power of two, at least 0x8000), owned by the caller
    unsigned int   winSize, wpos;
    unsigned int   slots;           // position slots
    unsigned int   r0, r1, r2;
    int            blockType;       // 0 = need a new block header
    int            blockLeft;
    bool           headerRead, odd; // odd: length of the block
    unsigned int   e8Size;          // not 0: the frames need LzxE8
    unsigned char  mainLens[LZX_MAX_MAIN];
    unsigned char  lenLens[LZX_MAX_LEN];
    LzxHuff        mainT, lenT, alnT, preT;
};

bool LzxInit(LzxCtx* c, unsigned char* window, unsigned int winSize);
// decodes outLen (<= 0x8000) bytes from one chunk; returns where they sit in the window, or 0 on a corrupt stream
const unsigned char* LzxChunk(LzxCtx* c, const unsigned char* in, unsigned int inLen, unsigned int outLen);
// undoes the E8 (x86 call) translation of a copy of the frame at image offset pos; 2005 files have it, PowerPC or not
void LzxE8(unsigned char* p, unsigned int len, unsigned int pos, unsigned int size);
