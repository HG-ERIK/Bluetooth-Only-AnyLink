// PC check for qr.h: prints the code of argv[1] as 0/1 rows, qr_test.py decodes it.
#include <stdio.h>
#include "qr.h"

int main(int argc, char** argv)
{
    QrCode qr;
    if (argc != 2 || !QrEncode(argv[1], qr)) return 1;
    for (int y = 0; y < QR_SIZE; ++y, putchar('\n'))
        for (int x = 0; x < QR_SIZE; ++x) putchar('0' + qr.dark[y][x]);
    return 0;
}
