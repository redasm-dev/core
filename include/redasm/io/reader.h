#pragma once

#include <redasm/config.h>
#include <redasm/support/scratch.h>

typedef struct RDReader RDReader;

typedef struct RDReaderBlock {
    const char* data;
    usize length;
    usize pos;
    void* userdata;
} RDReaderBlock;

typedef void (*RDReaderCallback)(const RDReaderBlock*);

RD_API RDReader* rd_reader_open(const char* filepath);
RD_API RDReader* rd_reader_open_data(const void* data, usize n);
RD_API RDReader* rd_reader_open_scratch(const RDScratchBuffer* sb);
RD_API bool rd_reader_close(RDReader* self);
RD_API void rd_reader_save(RDReader* self);
RD_API u64 rd_reader_restore(RDReader* self);
RD_API void rd_reader_seek(RDReader* self, u64 pos);
RD_API void rd_reader_skip(RDReader* self, usize n);
RD_API u64 rd_reader_tell(const RDReader* self);
RD_API u64 rd_reader_get_length(const RDReader* self);
RD_API bool rd_reader_has_error(const RDReader* self);
RD_API void rd_reader_clear_error(RDReader* self);
RD_API bool rd_reader_at_end(const RDReader* self);
RD_API usize rd_reader_read(RDReader* self, void* v, usize n);
RD_API usize rd_reader_read_block(RDReader* self, usize n, usize blocksize,
                                  RDReaderCallback cb, void* userdata);
RD_API bool rd_reader_read_exact(RDReader* self, void* v, usize n);
RD_API bool rd_reader_read_byte(RDReader* self, u8* v);
RD_API bool rd_reader_read_le16(RDReader* self, u16* v);
RD_API bool rd_reader_read_le32(RDReader* self, u32* v);
RD_API bool rd_reader_read_le64(RDReader* self, u64* v);
RD_API bool rd_reader_read_be16(RDReader* self, u16* v);
RD_API bool rd_reader_read_be32(RDReader* self, u32* v);
RD_API bool rd_reader_read_be64(RDReader* self, u64* v);
RD_API bool rd_reader_read_uleb128(RDReader* self, RDULeb128* v);
RD_API bool rd_reader_read_sleb128(RDReader* self, RDSLeb128* v);
RD_API const char* rd_reader_read_str(RDReader* self, usize* len);
RD_API usize rd_reader_peek(RDReader* self, void* v, usize n);
RD_API bool rd_reader_peek_exact(RDReader* self, void* v, usize n);
RD_API bool rd_reader_peek_byte(const RDReader* self, u8* v);
RD_API bool rd_reader_peek_le16(const RDReader* self, u16* v);
RD_API bool rd_reader_peek_le32(const RDReader* self, u32* v);
RD_API bool rd_reader_peek_le64(const RDReader* self, u64* v);
RD_API bool rd_reader_peek_be16(const RDReader* self, u16* v);
RD_API bool rd_reader_peek_be32(const RDReader* self, u32* v);
RD_API bool rd_reader_peek_be64(const RDReader* self, u64* v);
RD_API bool rd_reader_peek_uleb128(const RDReader* self, RDULeb128* v);
RD_API bool rd_reader_peek_sleb128(const RDReader* self, RDSLeb128* v);
RD_API const char* rd_reader_peek_str(RDReader* self, usize* len);
RD_API bool rd_reader_expect_byte(RDReader* self, u8 v);
RD_API bool rd_reader_expect_le16(RDReader* self, u16 v);
RD_API bool rd_reader_expect_le32(RDReader* self, u32 v);
RD_API bool rd_reader_expect_le64(RDReader* self, u64 v);
RD_API bool rd_reader_expect_be16(RDReader* self, u16 v);
RD_API bool rd_reader_expect_be32(RDReader* self, u32 v);
RD_API bool rd_reader_expect_be64(RDReader* self, u64 v);
