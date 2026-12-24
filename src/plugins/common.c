#include "common.h"
#include <redasm/support/logging.h>
#include <redasm/version.h>

static bool _rd_validate_plugin_id(const char* id) {
    assert(id);
    assert(*id);

    char prev = '.'; // leading '.' is rejected

    for(const char* p = id; *p; p++) {
        char c = *p;

        if(c == '.') {
            if(prev == '.') return false; // leading or consecutive dots
        }
        else {
            bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                      (c >= '0' && c <= '9') || c == '_';
            if(!ok) return false;
        }

        prev = c;
    }

    return prev != '.'; // no trailing dot
}

bool rd_i_validate_plugin(const char* id, const char* kind) {
    if(!id || !(*id)) {
        RD_LOG_FAIL("invalid %s-plugin id", kind);
        return false;
    }

    if(!_rd_validate_plugin_id(id)) {
        RD_LOG_FAIL("invalid %s-plugin id '%s' (allowed: a-z A-Z 0-9 _)", kind,
                    id);
        return false;
    }

    return true;
}

bool rd_i_validate_plugin_with_name(const char* id, const char* name,
                                    const char* kind) {
    if(!rd_i_validate_plugin(id, kind)) return false;

    if(!name || !(*name)) {
        RD_LOG_FAIL("invalid name for plugin '%s'", id);
        return false;
    }

    return true;
}
