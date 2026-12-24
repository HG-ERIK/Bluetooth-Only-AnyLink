#pragma once

#include <stdio.h>
#include "bt_chipset_db.h"

struct FwFile {
    bool   isOpen;
    bool   isNt;
    void*  hNt;
    FILE*  fp;
    u32    size;
};

bool   FwStore_Open(const char* rawPath, FwFile* out);
void   FwStore_Close(FwFile* f);
size_t FwStore_ReadAt(FwFile* f, u32 offset, u8* dst, size_t len);

const char* FwStore_GetRootsLabel();

bool   FwStore_DirExists(const char* dirPath);

bool   FwStore_ValidateCandidate(const char* name, const u8* hdr, size_t got, u32 fileSize,
                                 const char** outReason);

bool   FwStore_FindFirmware(const char* appsDir, const char* name,
                            char* outPath, size_t outCap,
                            char* outRoot, size_t rootCap);
bool   FwStore_FindAnyFirmware(const char* appsDir, const char* const* names, int count,
                               const char** outName, char* outPath, size_t outCap,
                               char* outRoot, size_t rootCap);
