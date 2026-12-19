#pragma once

#include "io/buffer.h"
#include <redasm/redasm.h>

typedef struct RDLoaderParseResult {
    RDLoader* loader;
    const RDProcessorPlugin* processorplugin;
} RDLoaderParseResult;

RDLoader* rd_i_loader_create(const RDLoaderPlugin* plugin);
void rd_i_loader_destroy(const RDLoaderPlugin* plugin, RDLoader* ldr);
const char* rd_i_loader_get_platform(const RDLoaderPlugin* plugin,
                                     const RDLoader* ldr);

RDLoaderParseResult rd_i_parse(const RDLoaderPlugin* plugin,
                               RDByteBuffer* inputbuf, const char* filepath);
