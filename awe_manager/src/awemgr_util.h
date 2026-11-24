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


#ifndef INCLUSION_GUARD_AWEMGR_UTIL_H
#define INCLUSION_GUARD_AWEMGR_UTIL_H

#include "awe_awc.h"     // for awc_ctl_t and type enums
#include "awe_cmd.h"     // for awecmd_st
#include "awe_comm.h"    // for awecomm_data
#include "awe_manager.h" // for awemgr_ctl_elem_info

#include "awemgr_api_logging.h"

#if defined(__cplusplus)
extern "C" {
#endif

typedef struct {
    int error_code;       /**< AWECore error ID (from Error.h) */
    const char *error_desc; /**< pointer to error description string */
} awecore_error_t;


// helper macro to check for a NULL handle parameter,
// bails out and reports error
#define AWEMGR_FAIL_ON_HANDLE_NULL(c)    if (!c) {        \
     AWEMGR_API_LOGE("Invalid argument: handle == NULL!: %s", #c);    \
     return awemgr_RC_ERR;                                \
     }

// helper macros to check an endpoint/core index parameter, bail out and report
// error. Both indices are packed into the tuning message header (four bits
// each), so an out of range value corrupts the header - including its length
// field - instead of just addressing a non-existing endpoint or core.
#define AWEMGR_FAIL_ON_ENDPOINT_INVALID(id)    if (((id) < 0) || ((id) >= MAX_AWE_ENDPOINTS)) {  \
     AWEMGR_API_LOGE("Invalid argument: endpoint %d is outside of supported values (0 to %d).",  \
                     (id), MAX_AWE_ENDPOINTS - 1);                                              \
     return awemgr_RC_ERR;                                \
     }

#define AWEMGR_FAIL_ON_CORE_INVALID(id)    if (((id) < 0) || ((id) >= MAX_AWE_CORES)) {          \
     AWEMGR_API_LOGE("Invalid argument: core %d is outside of supported values (0 to %d).",      \
                     (id), MAX_AWE_CORES - 1);                                                  \
     return awemgr_RC_ERR;                                \
     }



#define AWEMGR_FAIL_ON_ACQUIRE_BUFFER(comm_statement) \
    { int comm_rc = comm_statement; if (comm_rc != AWECOMM_RC_OK) { return awemgr_RC_ERR; } }


enum awemgr_vartype awctype_2_awemgrtype(awc_ctl_type_t awc_type);
void copy_ctl_info(awc_ctl_t* var_p, struct awemgr_ctl_elem_info *info);

void copyInfoFromAwcModule(struct awemgr_module *mod, const awc_module_t* awc_module);
void awemgr_copy_usrdata(const awc_dict_element* src, awemgr_userdata* dst);

/* maps an AWECOMM_RC_* code: timeout and failed communication keep their own code, everything else is awemgr_RC_ERR */
enum awemgr_rc awemgr_comm_rc_to_mgr_rc(int comm_rc);

enum awemgr_rc safe_transact(struct awecomm_data *comm_p, struct awecmd_st *buf_p, unsigned int *result_buffer_p, unsigned int result_buffer_size_in_words, unsigned int* rx_words_received_p);

/* queries the AWE instances; on success *nr_awe_instances_p (<= MAX_AWEMGR_INSTANCES) ids are copied into instance_numbers */
enum awemgr_rc get_awe_instance_ids(struct awemgr_data* mgr_p, unsigned int *nr_awe_instances_p, unsigned int instance_numbers[MAX_AWEMGR_INSTANCES]);

/**
 * Convert a float to FRACT32 (Q1.31) or FRACT16 (Q1.15): rounded to the nearest LSB and saturated,
 * so values >= 1.0 give the largest representable value and values <= -1.0 give -1.0. NaN gives 0.
 */
int32_t float_to_fract32(float f);
int16_t float_to_fract16(float f);

/**
 * Returns true if the value at data_p[index] is a float NaN. Only FLOAT controls can hold a NaN.
 */
bool control_value_is_nan(const uint32_t *data_p, unsigned int index, const awc_ctl_t *ctl_p);

/**
 * Quantizes a single control value along the range information of the control: a value outside
 * [min .. max] is clipped (logged at debug level, *clipped_p set to true), a value between two step grid points min + n * |step|
 * is rounded to the nearest one (halfway values go to the higher grid point). A value that needs no
 * change is copied unchanged. in_p and out_p point to one 32 bit word each, holding the value in the
 * representation of the control type.
 *
 * @param index[in] - index of the value in the written data, only used for logging
 * @param clipped_p[out] - set to true if the value has been clipped, left unchanged otherwise
 * @return awemgr_RC_OK, or awemgr_RC_ERR_INVALID_VAL for a float NaN
 */
enum awemgr_rc quantize_value(const uint32_t *in_p, uint32_t *out_p, unsigned int index, const awc_ctl_t *ctl_p,
                              bool *clipped_p);

/**
 * Checks a single control value against the range information of the control
 * (mgr.api.range_check.mode = strict): the value matches if quantize_value() leaves it unchanged, so
 * the same tolerances apply as when quantizing. A NaN never matches.
 *
 * @param data_p[in] - control data as 32 bit words; the value checked is data_p[index]
 * @return awemgr_RC_OK, or awemgr_RC_ERR_INVALID_VAL if the value doesn't match
 */
enum awemgr_rc check_value_range(const uint32_t *data_p, unsigned int index, const awc_ctl_t *ctl_p);

#if defined(__cplusplus)
}
#endif

#endif // INCLUSION_GUARD_AWEMGR_UTIL_H