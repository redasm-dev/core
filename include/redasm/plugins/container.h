#pragma once

#include <redasm/common.h>
#include <redasm/plugins/common.h>
#include <redasm/plugins/plugin.h>

typedef struct RDContainer RDContainer;
typedef struct RDContainerModel RDContainerModel;

// clang-format off
typedef struct RDContainerPlugin {
    RD_PLUGIN_HEADER

    usize instance_size;

    RDContainer* (*create)(const struct RDContainerPlugin*);
    void (*destroy)(RDContainer*);

    const char* (*get_name)(const RDContainer*);

    bool (*parse)(RDContainer*, const RDParseRequest*);
    bool (*list)(RDContainer*, RDContainerModel* m);
    bool (*extract)(RDContainer*, const RDContainerModel* m, usize row, RDScratchBuffer* out);
} RDContainerPlugin;
// clang-format on

// clang-format off
RD_API bool rd_register_container(const RDContainerPlugin* c);
RD_API bool rd_container_model_set_columns(RDContainerModel* self, const char** columns, usize n);
RD_API bool rd_container_model_add_row(RDContainerModel* self, const char* key, const char** cells, usize n, uptr userdata);
RD_API RDStringSlice rd_container_model_get_columns(const RDContainerModel* self);
RD_API usize rd_container_model_get_count(const RDContainerModel* self);
RD_API RDStringSlice rd_container_model_get_row(const RDContainerModel* self, usize row);
RD_API const char* rd_container_model_get_cell(const RDContainerModel* self, usize row, usize col);
RD_API const char* rd_container_model_get_key(const RDContainerModel* self, usize row);
RD_API uptr rd_container_model_get_userdata(const RDContainerModel* self, usize row);
RD_API bool rd_container_model_find(const RDContainerModel* self, const char* key, usize* row);
// clang-format on
