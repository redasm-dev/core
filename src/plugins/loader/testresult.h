#pragma once

#include "io/buffer.h"
#include "plugins/loader/option.h"
#include <redasm/plugins/loader/testresult.h>

typedef struct RDTestResult {
    RDTestResultKind kind;

    char* filepath;
    RDByteBuffer* input_buffer;

    union {
        const RDLoaderPlugin* loaderplugin;
        const RDContainerPlugin* containerplugin;
    };

    const RDProcessorPlugin* processorplugin;
    RDLoaderOptionBuilder loader_options;
    char* name;
    RDLoader* loader;
} RDTestResult;

RDTestResult* rd_i_testresult_create(const RDLoaderPlugin* ldr,
                                     const RDProcessorPlugin* proc,
                                     RDByteBuffer* inputbuf,
                                     const char* fileapth);

void rd_i_testresult_destroy(RDTestResult* self);
