#include "loader.h"
#include "core/state.h"
#include "io/reader.h"
#include "plugins/builtin/builtin.h"
#include "plugins/common.h"
#include "support/containers.h"
#include <redasm/allocator.h>
#include <redasm/support/logging.h>

RDLoader* rd_i_loader_create(const RDLoaderPlugin* plugin) {
    if(!plugin) return NULL;

    if(plugin->create) return plugin->create(plugin);
    if(plugin->instance_size) return rd_alloc0(1, plugin->instance_size);
    return NULL;
}

void rd_i_loader_destroy(const RDLoaderPlugin* plugin, RDLoader* ldr) {
    if(!plugin) return;

    if(plugin->destroy) plugin->destroy(ldr);
    if(!plugin->create && plugin->instance_size) rd_free(ldr);
}

const char* rd_i_loader_get_platform(const RDLoaderPlugin* plugin,
                                     const RDLoader* ldr) {
    if(!plugin || !plugin->get_platform) return NULL;
    return plugin->get_platform(ldr);
}

RDLoaderParseResult rd_i_parse(const RDLoaderPlugin* plugin,
                               RDByteBuffer* inputbuf, const char* filepath) {
    RDParseRequest req = {
        .filepath = filepath,
        .input = rd_i_reader_create((RDBuffer*)inputbuf),
        .name = rd_path_filename(filepath),
        .ext = rd_path_ext(filepath),
    };

    RDLoaderParseResult pr = {.loader = rd_i_loader_create(plugin)};

    if(plugin->parse(pr.loader, &req)) {
        if(plugin->get_processor) {
            const char* procid = plugin->get_processor(pr.loader);
            if(procid) pr.processorplugin = rd_processor_find(procid);
        }

        if(!pr.processorplugin)
            pr.processorplugin = rd_processor_find(RD_NULL_PROCESSOR_ID);

        assert(pr.processorplugin);
    }
    else {
        rd_i_loader_destroy(plugin, pr.loader);
    }

    rd_i_reader_destroy(req.input);
    return pr;
}

bool rd_register_loader(const RDLoaderPlugin* l) {
    if(!rd_i_validate_plugin(l->id, "loader")) return false;

    if(!l->get_name) {
        RD_LOG_FAIL("loader '%s' requires a name", l->id);
        return false;
    }

    if(!l->parse) {
        RD_LOG_FAIL("loader '%s' requires a parse function", l->id);
        return false;
    }

    if(!l->load) {
        RD_LOG_FAIL("loader '%s' requires a load function", l->id);
        return false;
    }

    if(l->create && l->instance_size) {
        RD_LOG_WARN(
            "loader '%s': 'instance_size' is ignored because 'create' is set",
            l->id);
    }

    if(rd_loader_find(l->id)) {
        RD_LOG_WARN("loader '%s' already registered", l->id);
        return false;
    }

    RD_LOG_DEBUG("registering loader '%s'", l->id);
    RDPlugin* plugin = rd_alloc(sizeof(*plugin));
    plugin->loader = l;
    vect_push(&rd_i_state.loaders, plugin);
    return true;
}
