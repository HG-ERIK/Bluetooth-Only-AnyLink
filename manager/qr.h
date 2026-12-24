// A small QR code encoder.
// shortcut: always version 13, level L, mask 0. Longer text than QR_MAX_TEXT needs a bigger version.
#pragma once
#include <string.h>

const int QR_SIZE = 69;
const int QR_MAX_TEXT = 425;

struct QrCode {
    unsigned char dark[QR_SIZE][QR_SIZE];   // [y][x]
};

inline unsigned char QrMultiply(unsigned char a, unsigned char b)
{
    int result = 0;
    for (int bit = 7; bit >= 0; --bit) {
        result = (result << 1) ^ ((result >> 7) * 0x11D);
        if ((b >> bit) & 1) result ^= a;
    }
    return (unsigned char)result;
}

// x, y is the centre. Finder patterns have radius 4 (with their white border), alignment patterns 2.
inline void QrSquare(QrCode& qr, int x, int y, int radius)
{
    for (int dy = -radius; dy <= radius; ++dy)
        for (int dx = -radius; dx <= radius; ++dx) {
            const int px = x + dx, py = y + dy;
            if (px < 0 || py < 0 || px >= QR_SIZE || py >= QR_SIZE) continue;
            const int ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy;
            const int ring = ax > ay ? ax : ay;
            qr.dark[py][px] = radius == 4 ? (ring != 2 && ring != 4) : ring != 1;
        }
}

inline bool QrEncode(const char* text, QrCode& qr)
{
    const int BLOCKS = 4, DATA = 107, ECC = 26, SIZE = QR_SIZE;
    const int length = (int)strlen(text);
    if (length > QR_MAX_TEXT) return false;

    // Byte mode (4 bits), length (16 bits), text, then padding.
    unsigned char data[BLOCKS * DATA];
    for (int i = 0; i < BLOCKS * DATA; ++i) data[i] = ((i - length) & 1) ? 0xEC : 0x11;
    data[0] = (unsigned char)(0x40 | (length >> 12));
    data[1] = (unsigned char)(length >> 4);
    data[2] = (unsigned char)(length << 4);
    for (int i = 0; i < length; ++i) {
        const unsigned char c = (unsigned char)text[i];
        data[2 + i] |= c >> 4;
        data[3 + i] = (unsigned char)(c << 4);
    }

    // Reed-Solomon error correction for each block.
    unsigned char divisor[ECC] = { 0 }, ecc[BLOCKS][ECC] = { { 0 } }, root = 1;
    divisor[ECC - 1] = 1;
    for (int i = 0; i < ECC; ++i) {
        for (int j = 0; j < ECC; ++j)
            divisor[j] = QrMultiply(divisor[j], root) ^ (j + 1 < ECC ? divisor[j + 1] : 0);
        root = QrMultiply(root, 2);
    }
    for (int b = 0; b < BLOCKS; ++b)
        for (int i = 0; i < DATA; ++i) {
            const unsigned char factor = data[b * DATA + i] ^ ecc[b][0];
            memmove(ecc[b], ecc[b] + 1, ECC - 1);
            ecc[b][ECC - 1] = 0;
            for (int j = 0; j < ECC; ++j) ecc[b][j] ^= QrMultiply(divisor[j], factor);
        }

    unsigned char words[BLOCKS * (DATA + ECC)];
    int count = 0;
    for (int i = 0; i < DATA; ++i) for (int b = 0; b < BLOCKS; ++b) words[count++] = data[b * DATA + i];
    for (int i = 0; i < ECC; ++i) for (int b = 0; b < BLOCKS; ++b) words[count++] = ecc[b][i];

    // Fixed patterns.
    const unsigned char EMPTY = 2;
    memset(qr.dark, EMPTY, sizeof(qr.dark));
    for (int i = 0; i < SIZE; ++i) qr.dark[6][i] = qr.dark[i][6] = (i & 1) == 0;
    QrSquare(qr, 3, 3, 4);
    QrSquare(qr, SIZE - 4, 3, 4);
    QrSquare(qr, 3, SIZE - 4, 4);
    const int centre[3] = { 6, 34, 62 };
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j)
            if (!(i == 0 && j == 0) && !(i == 0 && j == 2) && !(i == 2 && j == 0))
                QrSquare(qr, centre[i], centre[j], 2);

    const int FORMAT = 0x77C4;              // level L, mask 0
    for (int i = 0; i < 15; ++i) {
        const unsigned char bit = (FORMAT >> i) & 1;
        if (i < 8) {
            qr.dark[i < 6 ? i : i + 1][8] = bit;
            qr.dark[8][SIZE - 1 - i] = bit;
        } else {
            qr.dark[8][i == 8 ? 7 : 14 - i] = bit;
            qr.dark[SIZE - 15 + i][8] = bit;
        }
    }
    qr.dark[SIZE - 8][8] = 1;
    const int VERSION = 0x0D847;            // version 13
    for (int i = 0; i < 18; ++i) {
        const int a = SIZE - 11 + i % 3, b = i / 3;
        qr.dark[a][b] = qr.dark[b][a] = (VERSION >> i) & 1;
    }

    // Data zigzags up and down in columns two modules wide, from the right.
    int bit = 0;
    for (int right = SIZE - 1; right > 0; right -= 2) {
        if (right == 6) right = 5;
        const bool up = ((right + 1) & 2) == 0;
        for (int i = 0; i < SIZE; ++i) {
            const int y = up ? SIZE - 1 - i : i;
            for (int x = right; x > right - 2; --x) {
                if (qr.dark[y][x] != EMPTY) continue;
                const int value = (words[bit >> 3] >> (7 - (bit & 7))) & 1;
                qr.dark[y][x] = (unsigned char)(value ^ (((x + y) & 1) == 0));
                ++bit;
            }
        }
    }
    return bit == (int)sizeof(words) * 8;
}
