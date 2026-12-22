#include "model.h"
#include "support/containers.h"
#include <redasm/allocator.h>
#include <redasm/support/logging.h>
#include <redasm/support/utils.h>
#include <string.h>

static int _rd_container_rowkey_kcmp_pred(const void* k, const void* item) {
    const char* key = (const char*)k;
    const RDContainerRowKey* rk = item;
    return strcmp(key, rk->key);
}

RDContainerModel* rd_i_containermodel_create(void) {
    return rd_alloc0(1, sizeof(RDContainerModel));
}

void rd_i_containermodel_destroy(RDContainerModel* self) {
    if(!self) return;

    const char** it;
    vect_each(it, &self->columns) { rd_free((char*)*it); }
    vect_each(it, &self->cells) { rd_free((char*)*it); }

    RDContainerRowKey* rk;
    vect_each(rk, &self->keys) { rd_free(rk->key); }

    vect_destroy(&self->keys);
    vect_destroy(&self->columns);
    vect_destroy(&self->cells);
    vect_destroy(&self->userdata);
    rd_free(self);
}

bool rd_container_model_set_columns(RDContainerModel* self,
                                    const char** columns, usize n) {
    if(!self || !columns || !n) return false;

    if(!vect_is_empty(&self->columns)) {
        RD_LOG_WARN("container model columns already set");
        return false;
    }

    // validate before mutation
    for(usize i = 0; i < n; i++) {
        if(!columns[i] || !*columns[i]) {
            RD_LOG_WARN("container model column %zu has no title", i);
            return false;
        }
    }

    for(usize i = 0; i < n; i++)
        vect_push(&self->columns, rd_strdup(columns[i]));

    return true;
}

bool rd_container_model_add_row(RDContainerModel* self, const char* key,
                                const char** cells, usize n, uptr userdata) {
    if(!self) return false;

    if(vect_is_empty(&self->columns)) {
        RD_LOG_WARN("container model columns not set");
        return false;
    }

    const usize ROW = vect_length(&self->userdata);

    if(!key || !*key) {
        RD_LOG_WARN("row %zu has no key", ROW);
        return false;
    }

    if(n && !cells) {
        RD_LOG_WARN("NULL cells with %zu entries", n);
        return false;
    }

    const usize POS =
        vect_lower_bound(&self->keys, key, _rd_container_rowkey_kcmp_pred);

    if(POS < vect_length(&self->keys) &&
       !strcmp(vect_at(&self->keys, POS)->key, key)) {
        RD_LOG_WARN("duplicate key '%s' (row %zu rejected)", key, ROW);
        return false;
    }

    const usize N_COLS = vect_length(&self->columns);

    if(n > N_COLS) {
        RD_LOG_WARN(
            "row %zu has %zu cells but %zu columns, extra cells ignored", ROW,
            n, N_COLS);
    }

    for(usize i = 0; i < N_COLS; i++) {
        vect_push(&self->cells,
                  (i < n && cells[i]) ? rd_strdup(cells[i]) : NULL);
    }

    vect_ins(&self->keys, POS, ((RDContainerRowKey){rd_strdup(key), ROW}));
    vect_push(&self->userdata, userdata);
    return true;
}

RDStringSlice rd_container_model_get_columns(const RDContainerModel* self) {
    if(!self) return (RDStringSlice){0};
    return vect_to_slice(RDStringSlice, &self->columns);
}

usize rd_container_model_get_count(const RDContainerModel* self) {
    return self ? vect_length(&self->userdata) : 0;
}

RDStringSlice rd_container_model_get_row(const RDContainerModel* self,
                                         usize row) {
    if(!self || row >= vect_length(&self->userdata)) return (RDStringSlice){0};

    const usize N_COLS = vect_length(&self->columns);
    return (RDStringSlice){self->cells.data + (row * N_COLS), N_COLS};
}

const char* rd_container_model_get_cell(const RDContainerModel* self, usize row,
                                        usize col) {
    if(!self || row >= vect_length(&self->userdata)) return NULL;

    const usize N_COLS = vect_length(&self->columns);
    if(col >= N_COLS) return NULL;

    return self->cells.data[(row * N_COLS) + col];
}

const char* rd_container_model_get_key(const RDContainerModel* self,
                                       usize row) {
    if(!self) return NULL;

    // 'keys' is sorted by key, not by row: O(n), only used when extracting
    const RDContainerRowKey* rk;
    vect_each(rk, &self->keys) {
        if(rk->row == row) return rk->key;
    }

    return NULL;
}

uptr rd_container_model_get_userdata(const RDContainerModel* self, usize row) {
    if(!self || row >= vect_length(&self->userdata)) return 0;
    return self->userdata.data[row];
}

bool rd_container_model_find(const RDContainerModel* self, const char* key,
                             usize* row) {
    if(!self || !key) return false;

    const usize POS =
        vect_lower_bound(&self->keys, key, _rd_container_rowkey_kcmp_pred);

    if(POS >= vect_length(&self->keys) ||
       strcmp(self->keys.data[POS].key, key) != 0)
        return false;

    if(row) *row = self->keys.data[POS].row;
    return true;
}
