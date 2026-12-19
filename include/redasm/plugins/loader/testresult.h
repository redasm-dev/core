#pragma once

#include <redasm/config.h>
#include <redasm/plugins/loader/loader.h>

typedef enum {
    RD_TR_LOADER = 0,
    RD_TR_CONTAINER,
} RDTestResultKind;

typedef struct RDTestResult RDTestResult;

typedef struct RDTestResultSlice {
    RDTestResult* const* data;
    usize length;
} RDTestResultSlice;

// clang-format off
RD_API const RDLoaderPlugin* rd_testresult_get_loader_plugin(const RDTestResult* self);
RD_API const RDContainerPlugin* rd_testresult_get_container_plugin(const RDTestResult* self);
RD_API const RDProcessorPlugin* rd_testresult_get_processor_plugin(const RDTestResult* self);
RD_API const char* rd_testresult_get_name(const RDTestResult* self);
RD_API const char* rd_testresult_get_filepath(const RDTestResult* self);
RD_API RDLoaderOptionSlice rd_testresult_get_options(const RDTestResult* self);
RD_API RDLoaderOptionSlice rd_testresult_get_options_by_group(const RDTestResult* self, const char* group);
RD_API RDStringSlice rd_testresult_get_option_groups(const RDTestResult* self);
RD_API bool rd_testresult_set_option_bool(RDTestResult* self, const char* id, bool v);
// clang-format on
