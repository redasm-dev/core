#include "reader.h"
#include "core/context.h"
#include "core/segment.h"
#include "support/error.h"
#include "support/utils.h"
#include <redasm/support/logging.h>

typedef struct RDFlagsReader {
    RDReader base;
    const RDContext* context;
} RDFlagsReader;

static bool _rd_reader_seek(RDReader* self, u64 pos) {
    if(pos > self->buffer->length) pos = self->buffer->length;
    self->position = pos;
    return true;
}

static u64 _rd_reader_get_pos(const RDReader* self) { return self->position; }

static bool _rd_flagsreader_seek(RDReader* self, u64 pos) {
    RDFlagsReader* fr = (RDFlagsReader*)self;
    self->segment = rd_i_db_find_segment(fr->context, (RDAddress)pos);

    if(self->segment) {
        fr->base.position = rd_i_address2index(self->segment, (RDAddress)pos);
        fr->base.buffer = (RDBuffer*)self->segment->flags;
        fr->base.error = false;
        return true;
    }

    fr->base.buffer = NULL;
    fr->base.error = true;

    return false;
}

static u64 _rd_flagsreader_get_pos(const RDReader* self) {
    return rd_segment_get_start(self->segment) + self->position;
}

RDReader* rd_i_reader_create(RDBuffer* buf) {
    RDReader* self = rd_alloc(sizeof(*self));

    *self = (RDReader){
        .buffer = buf,
        .seek = _rd_reader_seek,
        .tell = _rd_reader_get_pos,
    };

    return self;
}

RDReader* rd_i_reader_create_owned(RDBuffer* buf) {
    RDReader* self = rd_i_reader_create(buf);
    if(self) self->buffer_owned = true;
    return self;
}

RDReader* rd_i_reader_create_flags(RDContext* ctx) {
    RDFlagsReader* self = rd_alloc(sizeof(*self));

    *self = (RDFlagsReader){
        .context = ctx,
        .base =
            {
                .seek = _rd_flagsreader_seek,
                .tell = _rd_flagsreader_get_pos,
            },
    };

    return (RDReader*)self;
}

void rd_i_reader_destroy(RDReader* self) {
    if(!self) return;

    if(!vect_is_empty(&self->stack))
        RD_LOG_WARN("reader stack is not empty (save/restore mismatch)");

    vect_destroy(&self->stack);
    vect_destroy(&self->read_block_buf);

    if(self->buffer_owned) rd_i_buffer_destroy(self->buffer);

    rd_free(self);
}

bool rd_reader_close(RDReader* self) {
    if(!self) return false;

    bool ok = !self->error;
    rd_i_reader_destroy(self);
    return ok;
}

RDReader* rd_reader_open(const char* filepath) {
    RDByteBuffer* buf = rd_i_readfile(filepath);
    return buf ? rd_i_reader_create_owned((RDBuffer*)buf) : NULL;
}

RDReader* rd_reader_open_data(const void* data, usize n) {
    RDByteBuffer* buf = rd_i_buffer_create_from_data(data, n);
    return buf ? rd_i_reader_create_owned((RDBuffer*)buf) : NULL;
}

RDReader* rd_reader_open_scratch(const RDScratchBuffer* sb) {
    if(!sb || rd_scratch_is_empty(sb)) return NULL;

    RDByteBuffer* b = rd_i_buffer_create_from_data(rd_scratch_data(sb),
                                                   rd_scratch_length(sb));
    return b ? rd_i_reader_create_owned((RDBuffer*)b) : NULL;
}

void rd_reader_save(RDReader* self) {
    vect_push(&self->stack, rd_reader_tell(self));
}

u64 rd_reader_restore(RDReader* self) {
    panic_if(vect_is_empty(&self->stack), "reader save/restore mismatch");
    rd_reader_seek(self, vect_pop_last(&self->stack));
    return rd_reader_tell(self);
}

bool rd_reader_seek(RDReader* self, u64 pos) { return self->seek(self, pos); }

void rd_reader_skip(RDReader* self, usize n) {
    rd_reader_seek(self, rd_reader_tell(self) + n);
}

u64 rd_reader_tell(const RDReader* self) { return self->tell(self); }
u64 rd_reader_get_length(const RDReader* self) { return self->buffer->length; }
bool rd_reader_has_error(const RDReader* self) { return self->error; }
void rd_reader_clear_error(RDReader* self) { self->error = false; }

bool rd_reader_at_end(const RDReader* self) {
    return self->error || self->position >= self->buffer->length;
}

usize rd_reader_read(RDReader* self, void* v, usize n) {
    if(self->error || !n) return 0;

    usize r = rd_i_buffer_read(self->buffer, self->position, v, n);
    self->position += r;
    return r;
}

usize rd_reader_read_block(RDReader* self, usize n, usize blocksize,
                           RDReaderCallback cb, void* userdata) {
    if(!self || self->error || !n || !blocksize || !cb) return 0;

    vect_resize(&self->read_block_buf, blocksize);

    RDReaderBlock b = {
        .pos = rd_reader_tell(self),
        .data = self->read_block_buf.data,
        .userdata = userdata,
    };

    usize remaining = n;

    while(remaining) {
        usize want = remaining < blocksize ? remaining : blocksize;
        usize n_read = rd_reader_read(self, self->read_block_buf.data, want);
        if(!n_read || self->error) break; // EOF reached

        b.length = n_read;
        cb(&b);
        b.pos += n_read;

        remaining -= n_read;
    }

    return n - remaining;
}

bool rd_reader_read_exact(RDReader* self, void* v, usize n) {
    if(self->error) return false;
    if(!n) return true;

    usize r = rd_i_buffer_read(self->buffer, self->position, v, n);

    if(r != n) {
        memset(v, 0, n);
        self->error = true;
        return false;
    }

    self->position += r;
    return true;
}

bool rd_reader_read_byte(RDReader* self, u8* v) {
    if(self->error || self->position >= self->buffer->length) return false;

    self->error = !rd_i_buffer_read_byte(self->buffer, self->position, v);
    if(!self->error) self->position += sizeof(u8);
    return !self->error;
}

bool rd_reader_read_le16(RDReader* self, u16* v) {
    if(self->error || self->position >= self->buffer->length) return false;

    self->error = !rd_i_buffer_read_le16(self->buffer, self->position, v);
    if(!self->error) self->position += sizeof(u16);
    return !self->error;
}

bool rd_reader_read_le32(RDReader* self, u32* v) {
    if(self->error || self->position >= self->buffer->length) return false;

    self->error = !rd_i_buffer_read_le32(self->buffer, self->position, v);
    if(!self->error) self->position += sizeof(u32);
    return !self->error;
}

bool rd_reader_read_le64(RDReader* self, u64* v) {
    if(self->error || self->position >= self->buffer->length) return false;

    self->error = !rd_i_buffer_read_le64(self->buffer, self->position, v);
    if(!self->error) self->position += sizeof(u64);
    return !self->error;
}

bool rd_reader_read_be16(RDReader* self, u16* v) {
    if(self->error || self->position >= self->buffer->length) return false;

    self->error = !rd_i_buffer_read_be16(self->buffer, self->position, v);
    if(!self->error) self->position += sizeof(u16);
    return !self->error;
}

bool rd_reader_read_be32(RDReader* self, u32* v) {
    if(self->error || self->position >= self->buffer->length) return false;

    self->error = !rd_i_buffer_read_be32(self->buffer, self->position, v);
    if(!self->error) self->position += sizeof(u32);
    return !self->error;
}

bool rd_reader_read_be64(RDReader* self, u64* v) {
    if(self->error || self->position >= self->buffer->length) return false;

    self->error = !rd_i_buffer_read_be64(self->buffer, self->position, v);
    if(!self->error) self->position += sizeof(u64);
    return !self->error;
}

bool rd_reader_read_uleb128(RDReader* self, RDULeb128* v) {
    if(v) *v = (RDULeb128){0};
    if(self->error) return false;

    RDULeb128 leb;

    if(!rd_i_buffer_read_uleb128(self->buffer, self->position, &leb)) {
        self->error = true;
        return false;
    }

    self->position += leb.length;
    if(v) *v = leb;
    return true;
}

bool rd_reader_read_sleb128(RDReader* self, RDSLeb128* v) {
    if(v) *v = (RDSLeb128){0};
    if(self->error) return false;

    RDSLeb128 leb;

    if(!rd_i_buffer_read_sleb128(self->buffer, self->position, &leb)) {
        self->error = true;
        return false;
    }

    self->position += leb.length;
    if(v) *v = leb;
    return true;
}

const char* rd_reader_read_str(RDReader* self, usize* len) {
    if(self->error || self->position >= self->buffer->length) return NULL;

    usize slen;
    const char* s = rd_i_buffer_read_str(self->buffer, self->position, &slen);

    if(s) {
        if(len) *len = slen;
        self->position += slen + 1;
    }
    else {
        self->error = true;
    }

    return s;
}

usize rd_reader_peek(RDReader* self, void* v, usize n) {
    if(self->error || !n) return 0;
    return rd_i_buffer_read(self->buffer, self->position, v, n);
}

bool rd_reader_peek_exact(RDReader* self, void* v, usize n) {
    if(self->error) return false;
    if(!n) return true;

    usize r = rd_i_buffer_read(self->buffer, self->position, v, n);

    if(r != n) {
        memset(v, 0, n);
        self->error = true;
        return false;
    }

    return true;
}

bool rd_reader_peek_byte(const RDReader* self, u8* v) {
    return !self->error && self->position < self->buffer->length &&
           rd_i_buffer_read_byte(self->buffer, self->position, v);
}

bool rd_reader_peek_le16(const RDReader* self, u16* v) {
    return !self->error && self->position < self->buffer->length &&
           rd_i_buffer_read_le16(self->buffer, self->position, v);
}

bool rd_reader_peek_le32(const RDReader* self, u32* v) {
    return !self->error && self->position < self->buffer->length &&
           rd_i_buffer_read_le32(self->buffer, self->position, v);
}

bool rd_reader_peek_le64(const RDReader* self, u64* v) {
    return !self->error && self->position < self->buffer->length &&
           rd_i_buffer_read_le64(self->buffer, self->position, v);
}

bool rd_reader_peek_be16(const RDReader* self, u16* v) {
    return !self->error && self->position < self->buffer->length &&
           rd_i_buffer_read_be16(self->buffer, self->position, v);
}

bool rd_reader_peek_be32(const RDReader* self, u32* v) {
    return !self->error && self->position < self->buffer->length &&
           rd_i_buffer_read_be32(self->buffer, self->position, v);
}

bool rd_reader_peek_be64(const RDReader* self, u64* v) {
    return !self->error && self->position < self->buffer->length &&
           rd_i_buffer_read_be64(self->buffer, self->position, v);
}

bool rd_reader_peek_uleb128(const RDReader* self, RDULeb128* v) {
    if(v) *v = (RDULeb128){0};
    if(self->error) return false;

    return rd_i_buffer_read_uleb128(self->buffer, self->position, v);
}

bool rd_reader_peek_sleb128(const RDReader* self, RDSLeb128* v) {
    if(v) *v = (RDSLeb128){0};
    if(self->error) return false;

    return rd_i_buffer_read_sleb128(self->buffer, self->position, v);
}

const char* rd_reader_peek_str(RDReader* self, usize* len) {
    if(self->error || self->position >= self->buffer->length) return NULL;
    return rd_i_buffer_read_str(self->buffer, self->position, len);
}

bool rd_reader_expect_byte(RDReader* self, u8 v) {
    u8 r;
    return rd_reader_read_byte(self, &r) && r == v;
}

bool rd_reader_expect_le16(RDReader* self, u16 v) {
    u16 r;
    return rd_reader_read_le16(self, &r) && r == v;
}

bool rd_reader_expect_le32(RDReader* self, u32 v) {
    u32 r;
    return rd_reader_read_le32(self, &r) && r == v;
}

bool rd_reader_expect_le64(RDReader* self, u64 v) {
    u64 r;
    return rd_reader_read_le64(self, &r) && r == v;
}

bool rd_reader_expect_be16(RDReader* self, u16 v) {
    u16 r;
    return rd_reader_read_be16(self, &r) && r == v;
}

bool rd_reader_expect_be32(RDReader* self, u32 v) {
    u32 r;
    return rd_reader_read_be32(self, &r) && r == v;
}

bool rd_reader_expect_be64(RDReader* self, u64 v) {
    u64 r;
    return rd_reader_read_be64(self, &r) && r == v;
}
