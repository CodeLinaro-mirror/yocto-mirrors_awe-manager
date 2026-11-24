/* MIT License
**
** Copyright (c) 2026 DSP Concepts, Inc.
**
** Permission is hereby granted, free of charge, to any person obtaining a copy
** of this software and associated documentation files (the "Software"), to deal
** in the Software without restriction, including without limitation the rights
** to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
** copies of the Software, and to permit persons to whom the Software is
** furnished to do so, subject to the following conditions:
**
** The above copyright notice and this permission notice shall be included in all
** copies or substantial portions of the Software.
**
** THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
** IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
** FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
** AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
** LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
** OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
** SOFTWARE.
**/


#include "awe_manager.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "awemgr_api_logging.h"
#include "awemgr_util.h"
#include "awe_comm.h"

#include "awe_config.h"
#include "awe_event.h"

extern int mgrevent_dispatcher(const aweevent_header* pHdr, const char* pPayload, const void* pUsrData);

/* ****************************************************************************
 * PRIVATE VARIABLES (STATIC)
 * ***************************************************************************/
#include "versioninfo.h"
static const char *awemgr_version = AWEMANAGER_VERSION;

/**
 * Structure to return texts for the awemgr_module_runtimestate values.
 */
const char* awemgr_module_runtimestate_as_string[MODULE_RUNTIME_UNKOWN] = {
    "ACTIVE",
    "BYPASS",
    "MUTED",
    "INACTIVE"
};

/* ****************************************************************************
 * TYPE DEFINITIONS (NON PUBLIC)
 * ***************************************************************************/
#include "types/awemgr_data.h"

/* ****************************************************************************
 * PRIVATE FUNCTIONS
 * ***************************************************************************/
static void printConfig(const char* key, const char* value, const char* description, void* context)
{
    AWEMGR_API_LOGD("%-30s%-20s%s",key, value, description);
}

// Callback for the range check configuration
static void RangeCheckCb(const char* key, const char* value, const char* description, void* context)
{
    struct awemgr_data *mgr_p = (struct awemgr_data *)context;
    if (mgr_p && mgr_p->config)
    {
        aweconfig_get_as_bool(mgr_p->config, key, &mgr_p->range_check_enabled);
    }
}

// Callback for the range check mode configuration
static void RangeCheckModeCb(const char* key, const char* value, const char* description, void* context)
{
    struct awemgr_data *mgr_p = (struct awemgr_data *)context;
    if ((mgr_p != NULL) && (value != NULL))
    {
        mgr_p->range_check_strict = (strcmp(value, CFG_VAL_RANGECHECK_STRICT) == 0);
        if (!mgr_p->range_check_strict && (strcmp(value, CFG_VAL_RANGECHECK_QUANTIZE) != 0))
        {
            AWEMGR_API_LOGW("Unknown value '%s' for %s, using '%s'", value, key, CFG_VAL_RANGECHECK_QUANTIZE);
        }
    }
}

// Allocates the scratch buffer used by awemgr_control_write(), sized like the tuning request buffer
static enum awemgr_rc alloc_write_scratch(struct awemgr_data *mgr_p)
{
    struct awecmd_st *buf_p = NULL;
    AWEMGR_FAIL_ON_ACQUIRE_BUFFER(awecomm_get_cmdbuf(mgr_p->comm_2_awe, AWEMGR_CHANNEL_0, &buf_p));
    unsigned int nr_words = (unsigned int)AWECMD_REQUESTBUFFER_SZ(buf_p);
    (void) awecomm_release_lock(mgr_p->comm_2_awe);

    mgr_p->write_scratch_p = calloc(nr_words, sizeof(uint32_t));
    if (mgr_p->write_scratch_p == NULL)
    {
        AWEMGR_API_LOGE("Memory allocation failed");
        return awemgr_RC_ERR;
    }
    mgr_p->write_scratch_words = nr_words;
    return awemgr_RC_OK;
}

// Removes the config listeners bound to this manager, so that a config outliving it (provided by the
// application) never calls back into freed memory, and destroys the config if it was created internally
static void release_config(struct awemgr_data *mgr_p)
{
    (void) aweconfig_remove_listener(mgr_p->config, CFG_MGR_RANGECHECK_ENABLED);
    (void) aweconfig_remove_listener(mgr_p->config, CFG_MGR_RANGECHECK_MODE);
    if (mgr_p->config_internally_allocated)
    {
        (void) aweconfig_destroy(&mgr_p->config);
    }
}

/* ****************************************************************************
 * PUBLIC FUNCTIONS - VERSION
 * ***************************************************************************/
const char *awemgr_get_version(void)
{
    return awemgr_version;
}

/* ****************************************************************************
 * PUBLIC FUNCTIONS - INIT/EXIT
 * ***************************************************************************/

enum awemgr_rc awemgr_init(awe_config** cfg_pp, struct awemgr_data **mgr_pp)
{
    if (mgr_pp == NULL)
    {
        AWEMGR_API_LOGE("Invalid argument: mgr_pp == NULL!");
        return awemgr_RC_ERR;  // todo: decent error code: invalid param
    }

    if (*mgr_pp != NULL)
    {
        AWEMGR_API_LOGE("Invalid argument: Either AWE Manager already initialized or *mgr_pp not initialized!");
        return awemgr_RC_ERR;  // todo: decent error code: already initialized!
    }

    // alloc internal own data structure
    struct awemgr_data *mgr_p = calloc(1, sizeof(struct awemgr_data));
    if (mgr_p == NULL)
    {
        AWEMGR_API_LOGE("Memory allocation failed");
        *mgr_pp = NULL;
        return awemgr_RC_ERR;
    }

    if (cfg_pp == NULL)
    {
        // config object not provided, create internally
        if(awemgr_config_create(&mgr_p->config) != awemgr_RC_OK)
        {
            AWEMGR_API_LOGE("Failed to create awe_config object");
            free(mgr_p); // free memory before returning
            return awemgr_RC_ERR;
        }
        mgr_p->config_internally_allocated = true;
    }
    else
    {
        AWEMGR_FAIL_ON_HANDLE_NULL(*cfg_pp);
        mgr_p->config = *cfg_pp;
        mgr_p->config_internally_allocated = false;
    }

    if ((aweconfig_add_listener(mgr_p->config, CFG_MGR_RANGECHECK_ENABLED, RangeCheckCb, mgr_p) != AWECFG_RC_OK) ||
        (aweconfig_add_listener(mgr_p->config, CFG_MGR_RANGECHECK_MODE, RangeCheckModeCb, mgr_p) != AWECFG_RC_OK))
    {
        // note: we should NEVER be here, as we ensured via code review here that
        // config and callback pointer are valid
        AWEMGR_API_LOGE("Failed to add callback in aweconfig");
    }

    if (aweconfig_from_envvar(mgr_p->config, AWEMGR_CFG_OVERRIDE) != AWECFG_RC_OK)
    {
        AWEMGR_API_LOGE("Failed to apply configuration from environment variable");
    }

    AWEMGR_API_LOGD("MGR Log configuration: %s", aweconfig_get(mgr_p->config, CFG_MGR_LOGLEVEL, NULL));
    AWEMGR_API_LOGD("AWC Log configuration: %s", aweconfig_get(mgr_p->config, CFG_AWC_LOGLEVEL, NULL));
    AWEMGR_API_LOGD("CMD Log configuration: %s", aweconfig_get(mgr_p->config, CFG_CMD_LOGLEVEL, NULL));
    AWEMGR_API_LOGD("OSAL Log configuration: %s", aweconfig_get(mgr_p->config, CFG_OSAL_LOGLEVEL, NULL));
    AWEMGR_API_LOGD("COMM Log configuration: %s", aweconfig_get(mgr_p->config, CFG_COMM_LOGLEVEL, NULL));
    AWEMGR_API_LOGD("CFG Log configuration: %s", aweconfig_get(mgr_p->config, CFG_CFG_LOGLEVEL, NULL));
    AWEMGR_API_LOGD("MGR RangeCheck Enabled: %s", aweconfig_get(mgr_p->config, CFG_MGR_RANGECHECK_ENABLED, NULL));
    AWEMGR_API_LOGD("MGR RangeCheck Mode: %s", aweconfig_get(mgr_p->config, CFG_MGR_RANGECHECK_MODE, NULL));

    // initialize the communication to AWE HostTask (ADSP)
    int comm_rc = awecomm_init(mgr_p->config, mgrevent_dispatcher, mgr_p, &mgr_p->comm_2_awe);
    if(comm_rc != AWECOMM_RC_OK)
    {
        AWEMGR_API_LOGE("comm init failed");

        release_config(mgr_p);
        free(mgr_p); // free memory before returning
        return awemgr_RC_ERR;
    }

    if (alloc_write_scratch(mgr_p) != awemgr_RC_OK)
    {
        awecomm_exit(&mgr_p->comm_2_awe);
        release_config(mgr_p);
        free(mgr_p); // free memory before returning
        return awemgr_RC_ERR;
    }

    AWEMGR_API_LOGD("AWE Manager initialized: version=%s", awemgr_version);
    AWEMGR_API_LOGD("Running with following Configurations:");
    AWEMGR_API_LOGD("%-30s%-20s%s", "Key", "Value", "Description");
    AWEMGR_API_LOGD("%-30s%-20s%s", "------------------------------", "--------------------", "------------------------------");

    aweconfig_foreach_item(mgr_p->config, printConfig, NULL);
    *mgr_pp = mgr_p;
    return awemgr_RC_OK;
}


enum awemgr_rc awemgr_exit(struct awemgr_data **mgr_pp)
{
    AWEMGR_FAIL_ON_HANDLE_NULL(mgr_pp);
    if (*mgr_pp == NULL)
    {
        AWEMGR_API_LOGW("AWE Manager already uninitialized(NULL)");
        return awemgr_RC_OK;
    }
    struct awemgr_data *mgr_p = *mgr_pp;
    // release memory of all AWC handlers - if any!
    for (int idx = 0; idx < MAX_AWE_ENDPOINTS; idx++)
    {
        (void)awemgr_unload_awc(mgr_p, idx);
    }

    awecomm_exit(&mgr_p->comm_2_awe);
    free(mgr_p->write_scratch_p);
    if(mgr_p->event_data != NULL)
    {
        aweevent_exit(&mgr_p->event_data);
    }
    release_config(mgr_p);
    free(mgr_p);
    *mgr_pp = NULL;

    AWEMGR_API_LOGI("AWE Manager exited: rc=%d", awemgr_RC_OK);
    return awemgr_RC_OK;
}

void awemgr_set_comm_observer(struct awemgr_data *mgr_p, comm_observer_cb_t cb, void *ctx)
{
    if (!mgr_p)
        return;
    awecomm_set_observer(mgr_p->comm_2_awe, (awecomm_buf_observer_cb) cb, ctx);
}


#ifdef POSSIBLY_FUTURE_EXTENSION

enum awemgr_rc  awemgr_get_variable(struct awemgr_ctx *ctx_p, int instanceId, int handle, struct awemgr_variable *var)
{
    if (instanceId >= ctx_p->instanceId) {
        AWEMGR_API_LOGE("Incorrect instanceID; does not fit to context");
        return awemgr_RC_ERR;  // todo: add correct error code
    }

    var->handle = handle;
    var->instanceId = instanceId;

    return awemgr_RC_OK;
}

enum awemgr_rc  awemgr_get_variable_by_name(struct awemgr_ctx *ctx_p, const char *control_name, struct awemgr_variable *var_p)
{
    AWEMGR_FAIL_ON_HANDLE_NULL(ctx_p);
    // todo: check control_name

    awc_ctl_t *ctl_p = awc_get_control_from_awc(ctx_p->awc, control_name);
    if (ctl_p == NULL)
    {
        AWEMGR_API_LOGE("Could not find handle for control name: %s", control_name);
        return awemgr_RC_ERR;  // todo: add correct error code
    }
    var_p->handle = ctl_p->handle;
    var_p->instanceId = ctx_p->instanceId;
    return awemgr_RC_OK;
}

enum awemgr_rc  awemgr_variable_write(struct awemgr_ctx *ctx_p, struct awemgr_variable var, int offset, void *data, int data_sz, bool noSetCall)
{
    // call awe_CMD to construct tuning message
    // EASEA: awectrl_transmit()
    return awemgr_RC_OK;
}

enum awemgr_rc  awemgr_variable_read(struct awemgr_ctx *ctx_p, struct awemgr_variable var, int offset, void *response_buffer, int response_buffer_size)
{
    // todo: check params
    return awemgr_RC_OK;
}
#endif // #ifdef POSSIBLY_FUTURE_EXTENSION

