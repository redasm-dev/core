#include "testresult.h"
#include "core/state.h"
#include "plugins/loader/loader.h"
#include "support/containers.h"

static bool _rd_part_loaders(const RDTestResult** tr) {
    return !((*tr)->loaderplugin->flags & RD_PF_LAST);
}

static RDTestResultSlice _rd_test(RDByteBuffer* inputbuf,
                                  const char* filepath) {
    if(!inputbuf) return (RDTestResultSlice){0};

    assert(filepath);
    vect_destroy(&rd_i_state.tests);

    if(rd_i_buffer_is_empty((RDBuffer*)inputbuf)) return (RDTestResultSlice){0};

    RDPlugin** it;
    vect_each(it, &rd_i_state.loaders) {
        const RDLoaderPlugin* loaderplugin = (*it)->loader;
        RD_LOG_DEBUG("testing '%s' ...", loaderplugin->id);

        RDLoaderParseResult pr = rd_i_parse(loaderplugin, inputbuf, filepath);
        if(!pr.processorplugin) continue;

        RDTestResult* tr = rd_i_testresult_create(
            loaderplugin, pr.processorplugin, inputbuf, filepath);
        tr->loader = pr.loader;

        tr->name = rd_strdup(loaderplugin->get_name(pr.loader));
        if(!tr->name) tr->name = rd_strdup(loaderplugin->id);
        assert(tr->name);

        if(loaderplugin->get_options)
            loaderplugin->get_options(tr->loader, &tr->loader_options);

        vect_push(&rd_i_state.tests, tr);
    }

    // Sort results by flags
    vect_stable_part(&rd_i_state.tests, _rd_part_loaders);
    return vect_to_slice(RDTestResultSlice, &rd_i_state.tests);
}

RDTestResultSlice rd_test_data(const char* data, usize n) {
    if(!data || !n) return (RDTestResultSlice){0};

    RDByteBuffer* input = rd_i_fromdata(data, n);
    return _rd_test(input, ":memory:");
}

RDTestResultSlice rd_test(const char* filepath) {
    if(!filepath) return (RDTestResultSlice){0};

    RDByteBuffer* input = rd_i_readfile(filepath);
    return _rd_test(input, filepath);
}

const RDLoaderPlugin*
rd_testresult_get_loader_plugin(const RDTestResult* self) {
    return self->loaderplugin;
}

const RDContainerPlugin*
rd_testresult_get_container_plugin(const RDTestResult* self) {
    return self->containerplugin;
}

const RDProcessorPlugin*
rd_testresult_get_processor_plugin(const RDTestResult* self) {
    return self->processorplugin;
}

const char* rd_testresult_get_name(const RDTestResult* self) {
    return self->name;
}

const char* rd_testresult_get_filepath(const RDTestResult* self) {
    return self->filepath;
}

RDLoaderOptionSlice rd_testresult_get_options(const RDTestResult* self) {
    return vect_to_slice(RDLoaderOptionSlice, &self->loader_options.options);
}

RDLoaderOptionSlice rd_testresult_get_options_by_group(const RDTestResult* self,
                                                       const char* group) {
    if(!self) return (RDLoaderOptionSlice){0};

    vect_clear(&rd_i_state.optgroup_buf);

    const RDLoaderOption* opt;
    vect_each(opt, &self->loader_options.options) {
        bool match = group ? (opt->group && !strcmp(opt->group, group))
                           : (opt->group == NULL);

        if(match) vect_push(&rd_i_state.optgroup_buf, *opt);
    }

    return vect_to_slice(RDLoaderOptionSlice, &rd_i_state.optgroup_buf);
}

RDStringSlice rd_testresult_get_option_groups(const RDTestResult* self) {
    return vect_to_slice(RDStringSlice, &self->loader_options.groups);
}

bool rd_testresult_set_option_bool(RDTestResult* self, const char* id, bool v) {
    if(!self || !id) return false;

    RDLoaderOption* opt;

    vect_each(opt, &self->loader_options.options) {
        if(strcmp(opt->id, id) != 0) continue;

        if(opt->kind != RD_LOPT_BOOL) {
            RD_LOG_FAIL("loader option '%s' is not a boolean", id);
            return false;
        }

        opt->value = v;
        return true;
    }

    RD_LOG_FAIL("unknown loader option '%s'", id);
    return false;
}

RDTestResult* rd_i_testresult_create(const RDLoaderPlugin* ldr,
                                     const RDProcessorPlugin* proc,
                                     RDByteBuffer* inputbuf,
                                     const char* filepath) {
    RDTestResult* self = rd_alloc(sizeof(*self));

    *self = (RDTestResult){
        .loaderplugin = ldr,
        .processorplugin = proc,
        .input_buffer = inputbuf,
        .filepath = rd_strdup(filepath),
    };

    rd_i_loader_option_init(&self->loader_options);
    return self;
}

void rd_i_testresult_destroy(RDTestResult* self) {
    if(!self) return;

    rd_i_loader_option_deinit(&self->loader_options);
    rd_i_loader_destroy(self->loaderplugin, self->loader);
    rd_free(self->name);
    rd_free(self->filepath);
    rd_free(self);
}
