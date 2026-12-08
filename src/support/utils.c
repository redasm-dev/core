#include "utils.h"
#include "core/state.h"
#include "io/buffer.h"
#include "support/containers.h"
#include "support/error.h"
#include "support/scratch.h"
#include <ctype.h>
#include <redasm/allocator.h>
#include <stdio.h>

#define _rd_rol_impl(val, n, bits)                                             \
    (((val) << ((n) & ((bits) - 1))) |                                         \
     ((val) >> (((bits) - (n)) & ((bits) - 1))))

#define _rd_ror_impl(val, n, bits)                                             \
    (((val) >> ((n) & ((bits) - 1))) |                                         \
     ((val) << (((bits) - (n)) & ((bits) - 1))))

static const RDBaseParams RD_BASE_DEFAULTS = {
    .base = 10,
    .with_radix = false,
    .with_sign = true,
    .fill = 0,
};

int rd_i_address_cmp_pred(const void* a, const void* b) {
    RDAddress addr1 = *(RDAddress*)a;
    RDAddress addr2 = *(RDAddress*)b;
    if(addr1 < addr2) return -1;
    if(addr1 > addr2) return 1;
    return 0;
}

int rd_i_address_kcmp_pred(const void* key, const void* item) {
    RDAddress k = *(RDAddress*)key;
    RDAddress i = *(RDAddress*)item;
    if(k < i) return -1;
    if(k > i) return 1;
    return 0;
}

int rd_i_strcmp_pred(const void* a, const void* b) {
    return strcmp(*(const char**)a, *(const char**)b);
}

int rd_i_strcmp_intern_pred(const void* a, const void* b) {
    return (int)((*(const char**)a) - (*(const char**)b));
}

int rd_i_strcmp_key_pred(const void* key, const void* s) {
    return strcmp((const char*)key, *(const char**)s);
}

RDByteBuffer* rd_i_fromdata(const void* data, usize n) {
    RDByteBuffer* b = rd_i_buffer_create(n);
    memcpy(b->data, data, n);
    return b;
}

RDByteBuffer* rd_i_readfile(const char* filepath) {
    if(!filepath) return NULL;

    FILE* fp = fopen(filepath, "rb");
    if(!fp) return NULL;

    fseek(fp, 0, SEEK_END);
    RDByteBuffer* b = rd_i_buffer_create((usize)ftell(fp));
    fseek(fp, 0, SEEK_SET);

    usize n = fread(b->data, 1, b->base.length, fp);
    fclose(fp);

    if(n != b->base.length) {
        RD_LOG_FAIL("read %zu bytes, expected %zu", n, b->base.length);
        rd_i_buffer_destroy((RDBuffer*)b);
        return NULL;
    }

    return b;
}

RDWriteFileResult rd_i_writefile(const char* filepath, const char* data,
                                 usize n) {
    FILE* fp = fopen(filepath, "wb");
    if(!fp) return RD_WRITEFILE_FAIL;

    usize written = fwrite(data, sizeof(char), n, fp);
    fclose(fp);
    if(written == n) return RD_WRITEFILE_OK;

    remove(filepath); // remove stale file
    RD_LOG_FAIL("written %zu bytes (expected %zu) file deleted", written, n);
    return RD_WRITEFILE_TRUNC;
}

const char* rd_i_tolower(char* s) {
    for(char* p = s; *p; p++)
        *p = (char)tolower((int)*p);

    return s;
}

u64 rd_align_up(u64 val, u64 align) {
    u64 diff = val % align;
    return diff ? (val + (align - diff)) : val;
}

char* rd_strdup(const char* s) {
    if(!s) return NULL;

    size_t n = strlen(s);
    char* d = rd_alloc(n + 1);
    d[n] = 0;
    return memcpy(d, s, n);
}

usize rd_strnlen(const char* s, usize n) {
    if(!s) return 0;

    // strnlen is POSIX, not ISO C (not even C23)
    const char* nul = memchr(s, '\0', n);
    return nul ? (usize)(nul - s) : n;
}

char* rd_stristr(const char* haystack, const char* needle) {
    if(!haystack || !needle) return NULL;
    if(!(*needle)) return (char*)haystack;

    for(; *haystack; haystack++) {
        if(tolower((unsigned char)*haystack) != tolower((unsigned char)*needle))
            continue;

        const char *h = haystack, *n = needle;

        while(*h && *n &&
              tolower((unsigned char)*h) == tolower((unsigned char)*n))
            h++, n++;

        if(!*n) return (char*)haystack;
    }

    return NULL;
}

int rd_stricmp(const char* a, const char* b) {
    if(a == b) return 0; // both NULL, or the same pointer
    if(!a) return -1;
    if(!b) return 1;

    while(*a && *b) {
        int d = tolower((unsigned char)*a) - tolower((unsigned char)*b);
        if(d) return d;
        a++;
        b++;
    }

    return tolower((unsigned char)*a) - tolower((unsigned char)*b);
}

int rd_strnicmp(const char* a, const char* b, int n) {
    while(n-- && *a && *b) {
        int d = tolower((unsigned char)*a) - tolower((unsigned char)*b);
        if(d) return d;
        a++;
        b++;
    }
    return n <= 0 ? 0 : tolower((unsigned char)*a) - tolower((unsigned char)*b);
}

const char* rd_i_escape_char(char c, bool isstr) {
    static char buf[5];

    switch(c) {
        case '\n': return "\\n";
        case '\r': return "\\r";
        case '\t': return "\\t";
        case '\\': return "\\\\";
        case '"': return isstr ? "\\\"" : "\"";
        case '\'': return isstr ? "'" : "\\'";
        case '\0': return "\\0";
        default: break;
    }

    if(isprint(c)) {
        buf[0] = c;
        buf[1] = '\0';
        return buf;
    }

    snprintf(buf, sizeof(buf), "\\x%02x", c);
    return buf;
}

const char* rd_i_escape_char16(u16 c, bool isstr) {
    if(c < 128) return rd_i_escape_char((char)c, isstr);

    // Latin-1 printable: convert to UTF-8 directly
    if(c >= 0xA0 && c <= 0xFF) {
        static char utf8_buf[3];
        utf8_buf[0] = (char)(0xC0 | (c >> 6));   // 0xC2 or 0xC3
        utf8_buf[1] = (char)(0x80 | (c & 0x3F)); // continuation byte
        utf8_buf[2] = '\0';
        return utf8_buf;
    }

    static char buf[8]; // \uXXXX + null
    snprintf(buf, sizeof(buf), "\\u%04x", c);
    return buf;
}

int rd_i_utf8_decode(const char* s, u32* cp) {
    u8 b = (u8)*s;

    if(b < 0x80) { // ASCII: 0xxxxxxx
        *cp = b;
        return 1;
    }

    if(b < 0xE0) { // 2 bytes: 110xxxxx 10xxxxxx
        *cp = (u32)((b & 0x1F) << 6) | (u32)((u8)s[1] & 0x3F);
        return 2;
    }

    if(b < 0xF0) { // 3 bytes: 1110xxxx 10xxxxxx 10xxxxxx
        *cp = (u32)((b & 0x0F) << 12) | (u32)(((u8)s[1] & 0x3F) << 6) |
              (u32)((u8)s[2] & 0x3F);
        return 3;
    }

    // 4 bytes: 11110xxx 10xxxxxx 10xxxxxx 10xxxxxx
    *cp = (u32)((b & 0x07) << 18) | (u32)(((u8)s[1] & 0x3F) << 12) |
          (u32)(((u8)s[2] & 0x3F) << 6) | (u32)((u8)s[3] & 0x3F);
    return 4;
}

const char* rd_i_to_base(i64 v, const RDBaseParams* p) {
    if(!p) p = &RD_BASE_DEFAULTS;
    panic_if(p->base < 2 || p->base > 36, "base %d is not valid", p->base);

    static const char DIGITS[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ";

    // 64 digits + "36#" + sign + NUL
    static char out[64 + 3 + 1 + 1];

    panic_if(p->fill >= 64, "fill overflow (%u >= 64)", p->fill);

    int c = sizeof(out) - 1;
    out[c] = '\0';

    // Work with unsigned magnitude to handle INTMAX_MIN safely
    bool is_neg = v < 0;
    uintmax_t u = is_neg ? ~(uintmax_t)v + 1 : (uintmax_t)v;

    // Build digits right-to-left
    unsigned int digit_start = (unsigned int)c;

    do {
        out[--c] = DIGITS[u % p->base];
        u /= p->base;
    } while(u > 0);

    unsigned int digit_count = digit_start - (unsigned int)c;

    // Zero-padding
    if(p->fill > 0) {
        while(digit_count < p->fill) {
            out[--c] = '0';
            digit_count++;
        }
    }

    // Radix: 0x, 0b, 0o, <base>#
    if(p->with_radix) {
        switch(p->base) {
            case 16:
                out[--c] = 'x';
                out[--c] = '0';
                break;

            case 2:
                out[--c] = 'b';
                out[--c] = '0';
                break;

            case 8:
                out[--c] = 'o';
                out[--c] = '0';
                break;

            default: {
                if(p->base == 10) break; // bare means decimal

                out[--c] = '#';
                unsigned int b = p->base;

                do {
                    out[--c] = (char)('0' + (b % 10));
                    b /= 10;
                } while(b);

                break;
            }
        }
    }

    // Sign
    if(p->with_sign) {
        if(is_neg)
            out[--c] = '-';
        else if(p->with_sign)
            out[--c] = '+';
    }

    return &out[c];
}

int rd_i_cp_push_utf8(RDCharVect* v, u32 cp) {
    if(cp <= 0x7F) {
        vect_push(v, (char)cp);
        return 1;
    }

    if(cp <= 0x7FF) {
        vect_push(v, (char)(0xC0 | (cp >> 6)));
        vect_push(v, (char)(0x80 | (cp & 0x3F)));
        return 2;
    }

    if(cp <= 0xFFFF) {
        vect_push(v, (char)(0xE0 | (cp >> 12)));
        vect_push(v, (char)(0x80 | ((cp >> 6) & 0x3F)));
        vect_push(v, (char)(0x80 | (cp & 0x3F)));
        return 3;
    }

    vect_push(v, (char)(0xF0 | (cp >> 18)));
    vect_push(v, (char)(0x80 | ((cp >> 12) & 0x3F)));
    vect_push(v, (char)(0x80 | ((cp >> 6) & 0x3F)));
    vect_push(v, (char)(0x80 | (cp & 0x3F)));
    return 4;
}

char* rd_i_vformat(RDCharVect* buf, const char* fmt, va_list args) {
    va_list args_copy;
    va_copy(args_copy, args);
    int len = vsnprintf(buf->data, vect_capacity(buf), fmt, args_copy);
    va_end(args_copy);

    if(len >= (int)vect_capacity(buf)) {
        vect_reserve(buf, (usize)len + 1);
        va_copy(args_copy, args);
        len = vsnprintf(buf->data, vect_capacity(buf), fmt, args_copy);
        va_end(args_copy);

        assert(len >= 0 && len < (int)vect_capacity(buf) &&
               "formatting buffer overflow");
    }

    assert(len >= 0 && "formatting failed");
    return buf->data;
}

char* rd_i_format(RDCharVect* buf, const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    char* result = rd_i_vformat(buf, fmt, args);
    va_end(args);
    return result;
}

const char* rd_format(const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    const char* result = rd_i_vformat(&rd_i_state.fmt_buf, fmt, args);
    va_end(args);
    return result;
}

const char* rd_format_to(RDScratchBuffer* buf, const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    const char* result = rd_i_vformat(&buf->impl, fmt, args);
    va_end(args);
    return result;
}

u8 rd_ror8(u8 val, u8 n) { return (u8)_rd_ror_impl(val, n, 8); }
u16 rd_ror16(u16 val, u16 n) { return (u16)_rd_ror_impl(val, n, 16); }
u32 rd_ror32(u32 val, u32 n) { return _rd_ror_impl(val, n, 32); }
u64 rd_ror64(u64 val, u64 n) { return _rd_ror_impl(val, n, 64); }
u8 rd_rol8(u8 val, u8 n) { return (u8)_rd_rol_impl(val, n, 8); }
u16 rd_rol16(u16 val, u16 n) { return (u16)_rd_rol_impl(val, n, 16); }
u32 rd_rol32(u32 val, u32 n) { return _rd_rol_impl(val, n, 32); }
u64 rd_rol64(u64 val, u64 n) { return _rd_rol_impl(val, n, 64); }
