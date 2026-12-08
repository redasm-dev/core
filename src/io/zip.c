#include "support/containers.h"
#include "support/utils.h"
#include <assert.h>
#include <inttypes.h>
#include <miniz.h>
#include <redasm/allocator.h>
#include <redasm/common.h>
#include <redasm/io/zip.h>
#include <redasm/support/logging.h>
#include <string.h>

#define RD_ZIP_MAX_UNCOMPRESSED (1ull << 30) // 1 GB
#define RD_ZIP_BUFFER_SIZE 4096

#define RD_ZIP_EOCD_COMMENT_MAX_LEN 0xFFFF
#define RD_ZIP_EOCD_SIZE 22

typedef struct RDZipInflate {
    RDScratchBuffer* out;
    u64 limit; // the entry's declared uncompressed_size
} RDZipInflate;

typedef enum {
    RD_ZIP_SECTION_INVALID = 0,
    RD_ZIP_SECTION_EOCD = 0x06054b50,
    RD_ZIP_SECTION_GLCD = 0x02014b50,
    RD_ZIP_SECTION_LOFH = 0x04034b50,
} RDZipSectionKind;

typedef struct RDZipEOCD {
    u16 disk_no;
    u16 cd_disk_no;
    u16 num_cd_entries_this_disk;
    u16 num_cd_entries;
    u32 cd_size;
    u32 cd_off;
    u16 comment_len;
    u64 comment_off; // reader offset
} RDZipEOCD;

typedef struct RDZipGLCD {
    u16 ver_made_by;
    u16 ver_needed_to_extract;
    u16 flags;
    u16 compression_method;
    u16 modified_time;
    u16 modified_date;
    u32 uncompressed_crc32;
    u32 compressed_size;
    u32 uncompressed_size;
    u16 filename_len;
    u16 extra_len;
    u16 comment_len;
    u16 disk_no_start;
    u16 internal_file_attr;
    u32 external_file_attr;
    u32 local_header_off;
    u64 filename_off;
    u64 extra_off;
    u64 comment_off;
} RDZipGLCD;

typedef struct RDZipLOFH {
    u16 ver_needed_to_extract;
    u16 flags;
    u16 compression_method;
    u16 modified_time;
    u16 modified_date;
    u32 uncompressed_crc32;
    u32 compressed_size;
    u32 uncompressed_size;
    u16 filename_len;
    u16 extra_len;
} RDZipLOFH;

typedef struct RDZipSection {
    u32 signature;

    union {
        RDZipEOCD eocd;
        RDZipGLCD glcd;
        RDZipLOFH lofh;
    };
} RDZipSection;

typedef struct RDZip {
    RDReader* reader;
    RDZipEOCD eocd;
    RDCharVect filename_buf;
} RDZip;

static bool _rd_zip_read_zip_eocd(RDReader* r, RDZipEOCD* v) {
    rd_reader_read_le16(r, &v->disk_no);
    rd_reader_read_le16(r, &v->cd_disk_no);
    rd_reader_read_le16(r, &v->num_cd_entries_this_disk);
    rd_reader_read_le16(r, &v->num_cd_entries);
    rd_reader_read_le32(r, &v->cd_size);
    rd_reader_read_le32(r, &v->cd_off);
    rd_reader_read_le16(r, &v->comment_len);

    if(rd_reader_has_error(r)) return false;

    v->comment_off = rd_reader_tell(r);
    rd_reader_skip(r, v->comment_len);

    return !rd_reader_has_error(r);
}

static bool _rd_zip_read_zip_glcd(RDReader* r, RDZipGLCD* v) {
    rd_reader_read_le16(r, &v->ver_made_by);
    rd_reader_read_le16(r, &v->ver_needed_to_extract);
    rd_reader_read_le16(r, &v->flags);
    rd_reader_read_le16(r, &v->compression_method);
    rd_reader_read_le16(r, &v->modified_time);
    rd_reader_read_le16(r, &v->modified_date);
    rd_reader_read_le32(r, &v->uncompressed_crc32);
    rd_reader_read_le32(r, &v->compressed_size);
    rd_reader_read_le32(r, &v->uncompressed_size);
    rd_reader_read_le16(r, &v->filename_len);
    rd_reader_read_le16(r, &v->extra_len);
    rd_reader_read_le16(r, &v->comment_len);
    rd_reader_read_le16(r, &v->disk_no_start);
    rd_reader_read_le16(r, &v->internal_file_attr);
    rd_reader_read_le32(r, &v->external_file_attr);
    rd_reader_read_le32(r, &v->local_header_off);

    if(rd_reader_has_error(r)) return false;

    v->filename_off = rd_reader_tell(r);
    rd_reader_skip(r, v->filename_len);

    v->extra_off = rd_reader_tell(r);
    rd_reader_skip(r, v->extra_len);

    v->comment_off = rd_reader_tell(r);
    rd_reader_skip(r, v->comment_len);

    return !rd_reader_has_error(r);
}

static bool _rd_zip_read_zip_lofh(RDReader* r, RDZipLOFH* v) {
    rd_reader_read_le16(r, &v->ver_needed_to_extract);
    rd_reader_read_le16(r, &v->flags);
    rd_reader_read_le16(r, &v->compression_method);
    rd_reader_read_le16(r, &v->modified_time);
    rd_reader_read_le16(r, &v->modified_date);
    rd_reader_read_le32(r, &v->uncompressed_crc32);
    rd_reader_read_le32(r, &v->compressed_size);
    rd_reader_read_le32(r, &v->uncompressed_size);
    rd_reader_read_le16(r, &v->filename_len);
    rd_reader_read_le16(r, &v->extra_len);

    return !rd_reader_has_error(r);
}

static bool _rd_zip_read_section(RDReader* r, RDZipSection* v) {
    rd_reader_read_le32(r, &v->signature);
    if(rd_reader_has_error(r)) return false;

    switch(v->signature) {
        case RD_ZIP_SECTION_EOCD: return _rd_zip_read_zip_eocd(r, &v->eocd);
        case RD_ZIP_SECTION_GLCD: return _rd_zip_read_zip_glcd(r, &v->glcd);
        case RD_ZIP_SECTION_LOFH: return _rd_zip_read_zip_lofh(r, &v->lofh);
        default: break;
    }

    return false;
}

static bool _rd_zip_is_zip64_eocd(const RDZipEOCD* v) {
    return v->num_cd_entries == 0xFFFF || v->cd_size == 0xFFFFFFFF ||
           v->cd_off == 0xFFFFFFFF;
}

static bool _rd_zip_is_zip64_glcd(const RDZipGLCD* v) {
    return v->compressed_size == 0xFFFFFFFF ||
           v->uncompressed_size == 0xFFFFFFFF ||
           v->local_header_off == 0xFFFFFFFF;
}

static bool _rd_zip_validate_eocd(const RDZipEOCD* v, u64 pos, u64 len) {
    if(_rd_zip_is_zip64_eocd(v)) {
        RD_LOG_FAIL("ZIP64 archives are not supported");
        return false;
    }

    // comment must fit inside the file (trailing junk after it is tolerated)
    if(pos + RD_ZIP_EOCD_SIZE + v->comment_len > len) return false;

    // single-disk archives only
    if(v->disk_no || v->cd_disk_no) return false;
    if(v->num_cd_entries_this_disk != v->num_cd_entries) return false;

    // central directory must lie entirely before the EOCD
    if((u64)v->cd_off + v->cd_size > pos) return false;

    // every central directory record is at least 46 bytes
    if((u64)v->num_cd_entries * 46 > v->cd_size) return false;

    return true;
}

static bool _rd_zip_find_eocd(RDReader* r, RDZipEOCD* eocd) {
    u64 len = rd_reader_get_length(r);
    if(len < RD_ZIP_EOCD_SIZE) return false;

    rd_reader_save(r);

    u64 last = len - RD_ZIP_EOCD_SIZE;
    u64 first = last > RD_ZIP_EOCD_COMMENT_MAX_LEN
                    ? last - RD_ZIP_EOCD_COMMENT_MAX_LEN
                    : 0;

    bool found = false;

    for(u64 pos = last + 1; pos-- > first;) {
        rd_reader_seek(r, pos);

        u32 sig;
        if(!rd_reader_read_le32(r, &sig) || sig != RD_ZIP_SECTION_EOCD)
            continue;

        if(!_rd_zip_read_zip_eocd(r, eocd)) {
            rd_reader_clear_error(r); // the error flag is sticky
            continue;
        }

        if(!_rd_zip_validate_eocd(eocd, pos, len)) continue;

        found = true;
        break;
    }

    rd_reader_restore(r);
    return found;
}

static void _rd_zip_append_block(const RDReaderBlock* b) {
    rd_scratch_append((RDScratchBuffer*)b->userdata, b->data, b->length);
}

static bool _rd_zip_read_cdfh(RDZip* self, RDZipEntry e, RDZipGLCD* glcd) {
    assert(glcd);

    u64 cd_start = self->eocd.cd_off;
    u64 cd_end = cd_start + self->eocd.cd_size;
    if(e.handle < cd_start || e.handle >= cd_end) return false;

    RDReader* r = self->reader;
    rd_reader_save(r);
    rd_reader_seek(r, e.handle);

    RDZipSection sect;
    bool ok = _rd_zip_read_section(r, &sect) &&
              sect.signature == RD_ZIP_SECTION_GLCD &&
              rd_reader_tell(r) <= cd_end; // name/extra/comment stay inside

    if(ok) *glcd = sect.glcd;

    rd_reader_clear_error(r);
    rd_reader_restore(r);
    return ok;
}

static bool _rd_zip_locate(RDZip* self, RDZipEntry e, RDZipGLCD* glcd,
                           u64* data_off) {
    if(!self || !glcd || !data_off) return false;
    if(!_rd_zip_read_cdfh(self, e, glcd)) return false; // step 1, shared

    if(_rd_zip_is_zip64_glcd(glcd)) {
        RD_LOG_FAIL("ZIP64 entries are not supported");
        return false;
    }

    RDReader* r = self->reader;
    rd_reader_save(r);
    rd_reader_seek(r, glcd->local_header_off);

    RDZipSection lh;
    bool ok =
        _rd_zip_read_section(r, &lh) && lh.signature == RD_ZIP_SECTION_LOFH;

    if(ok) {
        *data_off =
            rd_reader_tell(r) + lh.lofh.filename_len + lh.lofh.extra_len;

        if(*data_off + glcd->compressed_size > rd_reader_get_length(r)) {
            RD_LOG_FAIL("entry data exceeds the archive");
            ok = false;
        }
    }

    rd_reader_clear_error(r);
    rd_reader_restore(r);
    return ok;
}

static bool _rd_zip_copy(RDZip* self, u64 off, u64 size, RDScratchBuffer* buf) {
    if(!self || !buf) return false;

    RDReader* r = self->reader;
    if(off + size > rd_reader_get_length(r)) return false;

    rd_reader_save(r);
    rd_reader_seek(r, off);

    rd_scratch_clear(buf);
    rd_scratch_reserve(buf, size);

    if(size && rd_reader_read_block(r, size, RD_ZIP_BUFFER_SIZE,
                                    _rd_zip_append_block, buf) != size)
        goto fail;

    rd_reader_restore(r);
    return true;

fail:
    rd_scratch_clear(buf);
    rd_reader_clear_error(r);
    rd_reader_restore(r);
    return false;
}

static int _rd_zip_inflate_put(const void* data, int len, void* userdata) {
    RDZipInflate* z = (RDZipInflate*)userdata;

    // never produce more than the entry declared: this is the zip bomb guard
    if((u64)rd_scratch_length(z->out) + (u64)len > z->limit) return 0;

    rd_scratch_append(z->out, data, (usize)len);
    return 1;
}

static bool _rd_zip_inflate(RDZip* self, u64 off, const RDZipGLCD* glcd,
                            RDScratchBuffer* buf) {
    RDScratchBuffer* in = rd_scratch_create();
    bool ok = _rd_zip_copy(self, off, glcd->compressed_size, in);

    if(ok) {
        RDZipInflate z = {
            .out = buf,
            .limit = glcd->uncompressed_size,
        };

        rd_scratch_reserve(buf,
                           glcd->uncompressed_size); // capped by the caller

        usize n = rd_scratch_length(in);
        ok = tinfl_decompress_mem_to_callback(rd_scratch_data(in), &n,
                                              _rd_zip_inflate_put, &z, 0) == 1;

        if(!ok)
            RD_LOG_FAIL("deflate stream is corrupt or larger than declared");
    }

    rd_scratch_destroy(in);
    return ok;
}

static bool _rd_zip_stored(RDZip* self, u64 off, const RDZipGLCD* glcd,
                           RDScratchBuffer* buf) {
    return glcd->compressed_size == glcd->uncompressed_size &&
           _rd_zip_copy(self, off, glcd->compressed_size, buf);
}

typedef bool (*RDZipDecoder)(RDZip* self, u64 off, const RDZipGLCD* glcd,
                             RDScratchBuffer* buf);

static const struct {
    u16 method;
    RDZipDecoder decode;
} RD_ZIP_DECODERS[] = {
    {RD_ZIP_METHOD_STORED, _rd_zip_stored},
    {RD_ZIP_METHOD_DEFLATE, _rd_zip_inflate},
};

static RDZipDecoder _rd_zip_get_decoder(u16 method) {
    for(usize i = 0; i < rd_count_of(RD_ZIP_DECODERS); i++) {
        if(RD_ZIP_DECODERS[i].method == method)
            return RD_ZIP_DECODERS[i].decode;
    }

    return NULL;
}

static bool _rd_zip_method_supported(u16 method) {
    return _rd_zip_get_decoder(method) != NULL;
}

RDZip* rd_zip_open(RDReader* r) {
    if(!r) return NULL;

    RDZipEOCD eocd;
    if(!_rd_zip_find_eocd(r, &eocd)) return NULL;

    RDZip* self = rd_alloc0(1, sizeof(*self));
    self->eocd = eocd;
    self->reader = r;
    return self;
}

void rd_zip_close(RDZip* self) {
    if(!self) return;

    vect_destroy(&self->filename_buf);
    rd_free(self);
}

usize rd_zip_get_count(const RDZip* self) {
    return self ? self->eocd.num_cd_entries : 0;
}

RDZipIterator rd_zip_begin(const RDZip* self) {
    if(!self) return (RDZipIterator){0};

    return (RDZipIterator){
        .next_offset = (u64)self->eocd.cd_off,
        .index = 0,
    };
}

bool rd_zip_next(RDZip* self, RDZipIterator* it, RDZipEntry* e) {
    if(!self || !it || it->index >= self->eocd.num_cd_entries) return false;

    RDZipEntry cur = {.handle = it->next_offset};
    RDZipGLCD glcd;
    if(!_rd_zip_read_cdfh(self, cur, &glcd)) return false;

    // the comment is the last variable-length field of the record
    it->next_offset = glcd.comment_off + glcd.comment_len;
    it->index++;

    if(e) *e = cur;
    return true;
}

bool rd_zip_find(RDZip* self, const char* name, RDZipEntry* e) {
    if(!self || !name) return false;

    RDZipIterator it = rd_zip_begin(self);
    RDZipEntry entry;

    while(rd_zip_next(self, &it, &entry)) {
        const char* n = rd_zip_get_name(self, entry);
        if(!n || strcmp(n, name) != 0) continue;

        if(e) *e = entry;
        return true;
    }

    return false;
}

bool rd_zip_dump(RDZip* self, RDZipEntry e, RDScratchBuffer* buf) {
    if(!buf) return false;

    rd_scratch_clear(buf);

    RDZipGLCD glcd;
    u64 off;
    return _rd_zip_locate(self, e, &glcd, &off) &&
           _rd_zip_copy(self, off, glcd.compressed_size, buf);
}

bool rd_zip_extract(RDZip* self, RDZipEntry e, RDScratchBuffer* buf) {
    if(!buf) return false;
    rd_scratch_clear(buf);

    RDZipGLCD glcd;
    u64 off;
    if(!_rd_zip_locate(self, e, &glcd, &off)) return false;

    RDZipDecoder decode = _rd_zip_get_decoder(glcd.compression_method);

    if(!decode) {
        RD_LOG_FAIL("unsupported compression method %u (use rd_zip_dump)",
                    (unsigned)glcd.compression_method);
        return false;
    }

    if(glcd.uncompressed_size > RD_ZIP_MAX_UNCOMPRESSED) {
        RD_LOG_FAIL("entry declares %" PRIu32
                    " bytes, above the extraction limit",
                    glcd.uncompressed_size);
        return false;
    }

    if(!decode(self, off, &glcd, buf)) goto fail;

    // trust nothing the header claimed until the output proves it
    if(rd_scratch_length(buf) != glcd.uncompressed_size) {
        RD_LOG_FAIL("extracted size does not match the central directory");
        goto fail;
    }

    mz_ulong crc = mz_crc32(MZ_CRC32_INIT, (const u8*)rd_scratch_data(buf),
                            rd_scratch_length(buf));

    if(crc != glcd.uncompressed_crc32) {
        RD_LOG_FAIL("CRC-32 mismatch");
        goto fail;
    }

    return true;

fail:
    rd_scratch_clear(buf);
    return false;
}

bool rd_zip_stat(RDZip* self, RDZipEntry e, RDZipStat* st) {
    if(!self) return false;

    RDZipGLCD glcd;
    if(!_rd_zip_read_cdfh(self, e, &glcd)) return false;

    if(_rd_zip_is_zip64_glcd(&glcd)) {
        RD_LOG_FAIL("ZIP64 entries are not supported");
        return false;
    }

    bool is_dir = false;

    if(glcd.filename_len) { // only the last byte of the name is needed
        RDReader* r = self->reader;
        rd_reader_save(r);
        rd_reader_seek(r, glcd.filename_off + glcd.filename_len - 1);

        u8 last = 0;
        bool ok = rd_reader_read_byte(r, &last);

        rd_reader_clear_error(r);
        rd_reader_restore(r);
        if(!ok) return false;

        is_dir = last == '/' || last == '\\';
    }

    if(st) {
        *st = (RDZipStat){
            .is_dir = is_dir,
            .is_supported = _rd_zip_method_supported(glcd.compression_method),
            .method = glcd.compression_method,
            .compressed_size = glcd.compressed_size,
            .uncompressed_size = glcd.uncompressed_size,
        };
    }

    return true;
}

const char* rd_zip_get_name(RDZip* self, RDZipEntry e) {
    if(!self) return NULL;

    RDZipGLCD glcd;
    if(!_rd_zip_read_cdfh(self, e, &glcd)) return NULL;

    RDReader* r = self->reader;
    rd_reader_save(r);
    rd_reader_seek(r, glcd.filename_off);

    str_clear(&self->filename_buf);
    vect_resize(&self->filename_buf, glcd.filename_len);

    bool ok =
        rd_reader_read_exact(r, self->filename_buf.data, glcd.filename_len);

    rd_reader_clear_error(r);
    rd_reader_restore(r);
    if(!ok) return NULL;

    // an embedded NUL would make the name look shorter than it is
    if(memchr(self->filename_buf.data, '\0', glcd.filename_len)) {
        RD_LOG_WARN("entry name contains a NUL byte");
        return NULL;
    }

    str_push(&self->filename_buf, '\0');
    return self->filename_buf.data;
}
