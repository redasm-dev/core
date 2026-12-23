#include "core/context.h"
#include "core/mapping.h"
#include "core/segment.h"
#include "io/flagsbuffer.h"
#include "plugins/analyzer.h"
#include "project.h"
#include "support/containers.h"
#include "support/error.h"
#include "support/path.h"
#include <inttypes.h>
#include <miniz.h>
#include <redasm/support/logging.h>

static void _rd_toml_append_str(RDCharVect* v, const char* s) {
    str_push(v, '"');

    for(const unsigned char* p = (const unsigned char*)s; *p; p++) {
        switch(*p) {
            case '"': str_append(v, "\\\""); break;
            case '\\': str_append(v, "\\\\"); break;
            case '\b': str_append(v, "\\b"); break;
            case '\t': str_append(v, "\\t"); break;
            case '\n': str_append(v, "\\n"); break;
            case '\f': str_append(v, "\\f"); break;
            case '\r': str_append(v, "\\r"); break;

            default: {
                if(*p < 0x20 || *p == 0x7F) {
                    char esc[7];
                    snprintf(esc, sizeof(esc), "\\u%04X", *p);
                    str_append(v, esc);
                }
                else {
                    str_push(v, (char)*p);
                }

                break;
            }
        }
    }

    str_push(v, '"');
}

static const char* _rd_project_write_manifest(const RDContext* ctx,
                                              RDCharVect* v) {
    RDCharVect buf = {0};

    // clang-format off
    str_append(v, "[format]\n");
    str_append(v, rd_i_format(&buf, "api_version = 0x%X\n", RD_API_VERSION));
    str_append(v, "flags_compression = \"deflate\"\n");

    str_append(v, "file_name = ");
    _rd_toml_append_str(v, ctx->file_name);
    str_push(v, '\n');

    str_append(v, "\n[analysis]\n");
    str_append(v, rd_i_format(&buf, "min_string = %d\n", ctx->min_string));
    str_append(v, rd_i_format(&buf, "base_address = 0x%"PRIX64"\n", ctx->base_address));

    str_append(v, "string_terminators = [");

    for(usize i = 0; i < vect_length(&ctx->string_terminators); i++) {
        if(i) str_push(v, ',');

        const u8* t = vect_at(&ctx->string_terminators, i);
        str_append(v, rd_i_format(&buf, "%" PRIu8, *t));
    }

    str_append(v, "]\n");

    str_append(v, rd_i_format(&buf, "loader = \"%s\"\n", ctx->loaderplugin->id));
    str_append(v, rd_i_format(&buf, "processor = \"%s\"\n", ctx->processorplugin->id));

    if(ctx->platformplugin)
        str_append(v, rd_i_format(&buf, "platform = \"%s\"\n", ctx->platformplugin->id));

    str_append(v, "analyzers = [");

    for(usize i = 0; i < vect_length(&ctx->analyzerplugins); i++) {
        if(i) str_push(v, ',');

        const RDAnalyzerItem* ai = *vect_at(&ctx->analyzerplugins, i);

        str_append(v, rd_i_format(&buf, "{ id = \"%s\", is_selected = %s, n_runs = %zu}",
                                  ai->plugin->id, 
                                  ai->is_selected ? "true" : "false",
                                  ai->n_runs));
    }

    str_append(v, "]\n");

    if(ctx->entry_point.has_value)
        str_append(v, rd_i_format(&buf, "entry_point = 0x%" PRIX64 "\n", ctx->entry_point.value));
    // clang-format on

    vect_destroy(&buf);
    return v->data;
}

static void _rd_project_add_file_buf(mz_zip_archive* zip, const char* filename,
                                     const char* data, usize n, bool* ok) {
    if(!(*ok)) return;

    *ok = mz_zip_writer_add_mem(zip, filename, data, n,
                                (mz_uint)MZ_DEFAULT_COMPRESSION);

    if(!(*ok)) RD_LOG_FAIL("cannot write '%s'", filename);
}

static void _rd_project_add_file(mz_zip_archive* zip, const char* filename,
                                 const char* inputpath, bool* ok) {
    if(!(*ok)) return;
    RDByteBuffer* b = rd_i_readfile(inputpath);

    if(!b) {
        RD_LOG_FAIL("cannot open '%s'", inputpath);
        *ok = false;
        return;
    }

    _rd_project_add_file_buf(zip, filename, (const char*)b->data,
                             rd_i_buffer_get_length((RDBuffer*)b), ok);

    rd_i_buffer_destroy((RDBuffer*)b);
}

static bool _rd_export_input(RDContext* self, const char* filepath) {
    usize len = rd_i_buffer_get_length((RDBuffer*)self->input);

    switch(rd_i_writefile(filepath, (const char*)self->input->data, len)) {
        case RD_WRITEFILE_FAIL:
            RD_LOG_FAIL("cannot write to '%s'", filepath);
            return false;

        case RD_WRITEFILE_TRUNC:
            RD_LOG_FAIL("file '%s' is truncated", filepath);
            return false;

        case RD_WRITEFILE_OK:
            RD_LOG_INFO("input exported to '%s'", filepath);
            break;

        default: unreachable();
    }

    return true;
}

static bool _rd_export_patched_input(RDContext* self, const char* filepath) {
    const RDInputMappingVect* mappings = rd_i_db_get_mappings(self);

    usize len = rd_i_buffer_get_length((RDBuffer*)self->input);
    u8* input = rd_alloc(sizeof(char) * len);
    memcpy(input, self->input->data, len);
    bool ok = true;

    // apply patches
    RDInputMapping** it;
    vect_each(it, mappings) { // only mapped portions can be serialized
        const RDSegment* seg =
            rd_i_db_find_segment(self, rd_inputmapping_get_start(*it));
        panic_if(!seg, "cannot find segment %" PRIX64,
                 rd_inputmapping_get_start(*it));

        usize map_size = rd_inputmapping_get_size(*it);
        usize idx = rd_i_address2index(seg, rd_inputmapping_get_start(*it));
        usize end_idx = idx + map_size;

        for(usize i = idx; i < end_idx; i++) {
            if(!rd_flagsbuffer_has_patch(seg->flags, i)) continue;

            usize dst_offset = (*it)->offset + i;
            panic_if(dst_offset >= len, "destination offset out of range");

            u8 v;
            bool has_value = rd_flagsbuffer_get_value(seg->flags, i, &v);
            panic_if(!has_value, "patch @ %" PRIX64 " has not value",
                     rd_inputmapping_get_start(*it) + i);

            input[dst_offset] = v;
        }
    }

    switch(rd_i_writefile(filepath, (const char*)input, len)) {
        case RD_WRITEFILE_FAIL: {
            RD_LOG_FAIL("cannot write to '%s'", filepath);
            ok = false;
            break;
        }

        case RD_WRITEFILE_TRUNC: {
            RD_LOG_FAIL("file '%s' is truncated", filepath);
            ok = false;
            break;
        }

        case RD_WRITEFILE_OK:
            RD_LOG_INFO("patch input exported to '%s'", filepath);
            break;

        default: unreachable();
    }

    rd_free(input);
    return ok;
}

bool rd_export(RDContext* self, const char* filepath, RDExportFormat f) {
    switch(f) {
        case RD_EXPORT_DB: {
            if(rd_i_db_export(self, filepath)) {
                RD_LOG_INFO("DB exported to %s", filepath);
                return true;
            }

            break;
        }

        case RD_EXPORT_INPUT: return _rd_export_input(self, filepath);

        case RD_EXPORT_INPUT_PATCH:
            return _rd_export_patched_input(self, filepath);

        default: RD_LOG_FAIL("unsupported export format %d", f); break;
    }

    return false;
}

bool rd_project_save(RDContext* self, const char* filepath) {
    RDCharVect name_buf = {0};

    if(!filepath) {
        const char* stem = rd_path_stem(self->file_name);

        str_append(&name_buf, self->working_dir);
        str_push(&name_buf, RD_PATH_SEP);
        str_append(&name_buf, stem);
        str_append(&name_buf, ".rdx");

        filepath = name_buf.data;
    }

    char* tmpdbpath = NULL;
    RDCharVect buf = {0};
    mz_zip_archive zip = {0};
    bool ok = mz_zip_writer_init_file(&zip, filepath, 0);

    if(!ok) {
        RD_LOG_FAIL("cannot create project file '%s'", filepath);
        goto cleanup;
    }

    _rd_project_write_manifest(self, &buf);

    _rd_project_add_file_buf(&zip, RD_PROJECT_MANIFEST, buf.data,
                             vect_length(&buf), &ok);

    _rd_project_add_file_buf(
        &zip, self->file_name, (const char*)self->input->data,
        rd_i_buffer_get_length((RDBuffer*)self->input), &ok);

    tmpdbpath = rd_i_path_unique_tmppath(RD_PROJECT_DATABASE);

    if(!tmpdbpath) {
        RD_LOG_FAIL("temporary path creation failed");
        goto cleanup;
    }

    ok = rd_i_db_export(self, tmpdbpath);
    _rd_project_add_file(&zip, RD_PROJECT_DATABASE, tmpdbpath, &ok);
    remove(tmpdbpath);

    RDSegment** it;
    vect_each(it, &self->db->segments) {
        RDSegment* seg = *it;

        const char* flagsname =
            rd_i_format(&buf, "flags/%" PRIX64, seg->rel_start);

        _rd_project_add_file_buf(&zip, flagsname, (const char*)seg->flags->data,
                                 rd_i_buffer_get_length((RDBuffer*)seg->flags) *
                                     sizeof(*seg->flags->data),
                                 &ok);
    }

cleanup:
    if(ok) {
        mz_zip_writer_finalize_archive(&zip);
        RD_LOG_INFO("project saved in '%s'", filepath);
    }

    rd_free(tmpdbpath);
    mz_zip_writer_end(&zip);
    vect_destroy(&buf);
    vect_destroy(&name_buf);
    return ok;
}
