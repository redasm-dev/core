#pragma once

#include <redasm/config.h>
#include <redasm/io/reader.h>
#include <redasm/support/scratch.h>

typedef struct RDZip RDZip;

typedef enum {
    RD_ZIP_METHOD_STORED = 0,
    RD_ZIP_METHOD_DEFLATE = 8,
} RDZipMethod;

typedef struct RDZipIterator {
    u64 next_offset;
    usize index;
} RDZipIterator;

typedef struct RDZipEntry {
    u64 handle;
    const char* name;
    bool is_dir;
    u16 method;
    u64 uncompressed_size;
    u64 compressed_size;
} RDZipEntry;

// clang-format off
RD_API RDZip* rd_zip_open(RDReader* r);
RD_API void rd_zip_close(RDZip* self);
RD_API RDZipIterator rd_zip_begin(const RDZip* self);
RD_API bool rd_zip_next(RDZip* self, RDZipIterator* it, RDZipEntry* e);
RD_API bool rd_zip_find(RDZip* self, const char* name, RDZipEntry* e);
RD_API bool rd_zip_dump(RDZip* self, const RDZipEntry* e, RDScratchBuffer* buf);
RD_API bool rd_zip_extract(RDZip* self, const RDZipEntry* e, RDScratchBuffer* buf);
// clang-format on
