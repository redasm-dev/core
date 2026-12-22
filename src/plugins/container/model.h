#pragma once

#include "support/utils.h"
#include <redasm/config.h>
#include <redasm/plugins/container.h>

typedef struct RDContainerRowKey {
    char* key;
    usize row;
} RDContainerRowKey;

typedef struct RDContainerModel {
    RDStringVect columns;
    RDStringVect cells;

    struct {
        RDContainerRowKey* data;
        usize length;
        usize capacity;
    } keys; // sorted by 'key'

    struct {
        uptr* data;
        usize length;
        usize capacity;
    } userdata; // one per row
} RDContainerModel;

RDContainerModel* rd_i_containermodel_create(void);
void rd_i_containermodel_destroy(RDContainerModel* self);
