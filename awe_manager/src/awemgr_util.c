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

#include "awemgr_util.h"
#include "awemgr_api_logging.h"
#include "types/awemgr_limits.h"
#include "types/awemgr_data.h"
#include "awe_comm.h"       // for awecomm_transact
#include "awe_cmd.h"        // for awecmd_response_getData
#include <math.h>           // for fmod, fabs, floor, round, isnan
#include <float.h>          // for FLT_EPSILON
#include <inttypes.h>       // for PRId64
#include <string.h>         // for memcpy

#if defined(_MSC_VER)
static __declspec(thread) awecore_error_t awemgr_tls_error = {0, "No Error"};
#else
static _Thread_local awecore_error_t awemgr_tls_error = {0, "No Error"};
#endif


int awemgr_get_awe_error_code(void)
{
    return awemgr_tls_error.error_code;
}

const char* awemgr_get_awe_error_string(void)
{
    return awemgr_tls_error.error_desc;
}


enum awemgr_vartype awctype_2_awemgrtype(awc_ctl_type_t awc_type)
{
    enum awemgr_vartype awemgr_type = AWEMGR_VARTYPE_UNDEF;

    switch(awc_type)
    {
        case AWC_CTL_FLOAT:
            awemgr_type = AWEMGR_VARTYPE_FLOAT;
            break;
        case AWC_CTL_UINT32:
            awemgr_type = AWEMGR_VARTYPE_UNSIGNED_INTEGER;
            break;
        case AWC_CTL_INT32:
            awemgr_type = AWEMGR_VARTYPE_INTEGER;
            break;
        case AWC_CTL_ENUM:
            awemgr_type = AWEMGR_VARTYPE_ENUM;
            break;
        case AWC_CTL_BOOL:
            awemgr_type = AWEMGR_VARTYPE_BOOL;
            break;
        case AWC_CTL_FRACT32:
            awemgr_type = AWEMGR_VARTYPE_FRACT32;
            break;
        case AWC_CTL_FRACT16:
            awemgr_type = AWEMGR_VARTYPE_FRACT16;
            break;
        case AWC_CTL_UNKNOWN:
        default:
            AWEMGR_API_LOGW("Unhandled variable type in awctype_2_awemgrtype: AWC = %s(%d)", awc_get_typename(awc_type), awc_type);
            break;
    }
    return awemgr_type;
}

void copy_ctl_info(awc_ctl_t* var_p, struct awemgr_ctl_elem_info *info)
{
    info->id.name = var_p->fullname;
    info->id.type = awctype_2_awemgrtype(var_p->type);
    info->id.nr_items = var_p->size;
    info->id.parentName = var_p->module ? var_p->module->name : NULL;
    info->id.alias = var_p->alias;
    info->range_enabled = var_p->checkRange;
    switch(info->id.type)
    {
        case AWEMGR_VARTYPE_UNSIGNED_INTEGER:
            info->range.u32.min = (uint32_t)var_p->range.min;
            info->range.u32.max = (uint32_t)var_p->range.max;
            info->range.u32.step = (uint32_t)var_p->range.step;
            break;
        case AWEMGR_VARTYPE_INTEGER:
        case AWEMGR_VARTYPE_BOOL:
            info->range.i32.min = (int32_t)var_p->range.min;
            info->range.i32.max = (int32_t)var_p->range.max;
            info->range.i32.step = (int32_t)var_p->range.step;
            break;
        case AWEMGR_VARTYPE_FRACT32:
        case AWEMGR_VARTYPE_FRACT16:
        case AWEMGR_VARTYPE_FLOAT:
            info->range.f32.min = (float)var_p->range.min;
            info->range.f32.max = (float)var_p->range.max;
            info->range.f32.step = (float)var_p->range.step;
            break;
        default:
            AWEMGR_API_LOGW("Unhandled variable type in copy_ctl_info: %s", awemgr_vartype_to_string(info->id.type));
            break;
    }
}

void copyInfoFromAwcModule(struct awemgr_module *mod, const awc_module_t* awc_module)
{
    mod->objectId = awc_module->objectid;
    mod->classId = awc_module->classid;
    mod->name = awc_module->name;
    mod->alias = awc_module->alias;
};

void awemgr_copy_usrdata(const awc_dict_element* src, awemgr_userdata* dst)
{
    if((src != NULL) && (dst != NULL))
    {
        dst->key = src->key;
        dst->type = (awemgr_userdata_type)src->type;
        dst->value.str = src->value.str;
    }
}


enum awemgr_rc awemgr_comm_rc_to_mgr_rc(int comm_rc)
{
    enum awemgr_rc rc;

    switch (comm_rc)
    {
        case AWECOMM_RC_OK:
            rc = awemgr_RC_OK;
            break;
        case AWECOMM_RC_TIMEOUT:
            rc = awemgr_RC_COMM_TIMEOUT;
            break;
        case AWECOMM_RC_FAIL_COMM:
            rc = awemgr_RC_COMM_FAIL;
            break;
        default:
            rc = awemgr_RC_ERR;
            break;
    }
    return rc;
}

enum awemgr_rc safe_transact(struct awecomm_data *comm_p, struct awecmd_st *buf_p, unsigned int *result_buffer_p, unsigned int result_buffer_size_in_words, unsigned int* rx_words_received_p)
{
    int comm_rc = awecomm_transact_on_cmdbuf(comm_p, buf_p);
    if(comm_rc != AWECOMM_RC_OK)
    {
        return awemgr_comm_rc_to_mgr_rc(comm_rc);
    }

    int cmd_rc = awecmd_response_getData(buf_p, result_buffer_p, result_buffer_size_in_words, rx_words_received_p);

    awemgr_tls_error.error_code = buf_p->error_code;
    awemgr_tls_error.error_desc = buf_p->error_desc;

    if(cmd_rc == AWECMD_RC_AWE_ERR)
    {
        AWEMGR_API_LOGE("Could not parse response.");
        return awemgr_RC_AWECORE_ERROR;
    }
    else if(cmd_rc == AWECMD_RC_ERR)
    {
        return awemgr_RC_ERR;
    }
    return awemgr_RC_OK;
}

float awemgr_getCpuPercentage(awemgr_cpuinfo* cpu_p)
{
    return 100.0f * (float)(unsigned)(cpu_p->AverageCycles>>8) / (float)(unsigned)(cpu_p->TimePerProcess>>8);
}

enum awemgr_rc get_awe_instance_ids(struct awemgr_data* mgr_p, unsigned int *nr_awe_instances_p, unsigned int instance_numbers[MAX_AWEMGR_INSTANCES])
{
    // nr of instances followed by up to MAX_AWEMGR_INSTANCES instance ids; local, so concurrent callers do not share it
    unsigned int rx_buffer[MAX_AWEMGR_INSTANCES + 1U] = { 0 };

    *nr_awe_instances_p = 0;

    struct awecmd_st *buf_p = NULL;

    AWEMGR_FAIL_ON_ACQUIRE_BUFFER(awecomm_get_cmdbuf(mgr_p->comm_2_awe, AWEMGR_CHANNEL_0, &buf_p));

    // first... get number of CPU cores the system supports
    awecmd_getNrCores(buf_p, 0, 0);

    // the response is encoded into rx_buffer (1: nr of cores, 2++: instance nr )
    unsigned int rx_words_received = 0;
    enum awemgr_rc rc = safe_transact(mgr_p->comm_2_awe, buf_p, rx_buffer, sizeof(rx_buffer) / sizeof(rx_buffer[0]), &rx_words_received);

    (void) awecomm_release_lock(mgr_p->comm_2_awe);

    if(rc != awemgr_RC_OK)
    {
        AWEMGR_API_LOGE("Could not request number of cores.");
        return rc;
    }

    // never trust the instance count: callers index fixed size arrays with it
    if ((rx_words_received == 0U) ||
        (rx_buffer[0] > MAX_AWEMGR_INSTANCES) ||
        (rx_buffer[0] > (rx_words_received - 1U)))
    {
        AWEMGR_API_LOGE("Invalid number of instances: %u (%u words received, max. %u instances)",
            (rx_words_received > 0U) ? rx_buffer[0] : 0U, rx_words_received, (unsigned int)MAX_AWEMGR_INSTANCES);
        return awemgr_RC_ERR;
    }

    for (unsigned int idx = 0U; idx < rx_buffer[0]; idx++)
    {
        instance_numbers[idx] = rx_buffer[idx + 1U];
    }
    *nr_awe_instances_p = rx_buffer[0];

    return awemgr_RC_OK;
}

// resolution (one LSB) of the fixed-point formats
#define FRACT32_LSB (1.0 / 2147483648.0)    // 2^-31
#define FRACT16_LSB (1.0 / 32768.0)         // 2^-15

// Converts to a fixed-point value with the given resolution: rounded to the nearest LSB and saturated
// to [raw_min .. raw_max], so that 1.0 (not representable) becomes the largest value. NaN becomes 0.
static int32_t double_to_fract(double d, double lsb, double raw_min, double raw_max)
{
    if (isnan(d) != 0)
    {
        return 0;
    }
    double raw = round(d / lsb);
    if (raw > raw_max)
    {
        raw = raw_max;
    }
    if (raw < raw_min)
    {
        raw = raw_min;
    }
    return (int32_t)raw;
}

static int32_t double_to_fract32(double d)
{
    return double_to_fract(d, FRACT32_LSB, (double)INT32_MIN, (double)INT32_MAX);
}

static int32_t double_to_fract16(double d)
{
    return double_to_fract(d, FRACT16_LSB, (double)INT16_MIN, (double)INT16_MAX);
}

int32_t float_to_fract32(float f)
{
    return double_to_fract32((double)f);
}

int16_t float_to_fract16(float f)
{
    return (int16_t)double_to_fract16((double)f);
}


/* ****************************************************************************
 * QUANTIZATION AND RANGE CHECK OF CONTROL VALUES (mgr.api.range_check.mode)
 * ***************************************************************************/

// A value closer than the tolerance (in steps) to a grid point is treated as being on it, a value
// closer than the tolerance to the middle between two grid points as being exactly in the middle.
// The tolerance covers the representation error of the type, at least QUANTIZE_MIN_TOLERANCE_STEPS;
// it is limited so that rounding stays meaningful for steps close to the resolution of the type.
#define QUANTIZE_MIN_TOLERANCE_STEPS 1e-6
#define QUANTIZE_MAX_TOLERANCE_STEPS 0.25

// Representation error of a value of the given type: one LSB for fixed-point, else that of float32
static double type_resolution(double val, awc_ctl_type_t type)
{
    double resolution;
    switch (type)
    {
        case AWC_CTL_FRACT32:
            resolution = FRACT32_LSB;
            break;
        case AWC_CTL_FRACT16:
            resolution = FRACT16_LSB;
            break;
        default:
            resolution = fabs(val) * (double)FLT_EPSILON;
            break;
    }
    return resolution;
}

static double quantize_tolerance_steps(double val, double step_abs, awc_ctl_type_t type)
{
    double tol = fmax(type_resolution(val, type) / step_abs, QUANTIZE_MIN_TOLERANCE_STEPS);
    return fmin(tol, QUANTIZE_MAX_TOLERANCE_STEPS);
}

// Clips a value to [min .. max] and rounds it to the nearest point of the grid min + n * |step|;
// halfway values go to the higher grid point. A value outside [min .. max] by no more than the
// representation error of its type (e.g. the FRACT32 value closest to a limit) is kept as given. If max is not on the grid, it takes the place of the
// first grid point above it, so max itself stays allowed. Returns true if the value has been changed,
// *clipped_p is set to true if it has been clipped (left unchanged otherwise).
static bool quantize_double(double *val_p, const awc_ctl_t *ctl_p, unsigned int index, bool *clipped_p)
{
    const double val = *val_p;
    const double min = ctl_p->range.min;
    const double max = ctl_p->range.max;
    const double step_abs = fabs(ctl_p->range.step);
    // the value of the type closest to a limit is off by at most half its resolution there
    const double res_min = 0.5 * type_resolution(min, ctl_p->type);
    const double res_max = 0.5 * type_resolution(max, ctl_p->type);

    if (val < (min - res_min))
    {
        AWEMGR_API_LOGD("Value %f at index %u is below the allowed range [%f .. %f] for control: %s. Clipped to %f",
                        val, index, min, max, ctl_p->fullname, min);
        *val_p = min;
        *clipped_p = true;
        return true;
    }
    if (val > (max + res_max))
    {
        AWEMGR_API_LOGD("Value %f at index %u is above the allowed range [%f .. %f] for control: %s. Clipped to %f",
                        val, index, min, max, ctl_p->fullname, max);
        *val_p = max;
        *clipped_p = true;
        return true;
    }
    if ((val < min) || (val > max) || (step_abs == 0.0))
    {
        return false;  // off a limit by the representation error only, or no step: keep the value as given
    }

    const double n = (val - min) / step_abs;
    const double tol = quantize_tolerance_steps(val, step_abs, ctl_p->type);
    if ((fabs(n - round(n)) <= tol) || (fabs(max - val) <= (tol * step_abs)))
    {
        return false;  // already on the grid or at max: keep the value as given
    }

    const double lower = min + (floor(n) * step_abs);
    double upper = lower + step_abs;
    if (upper > max)
    {
        upper = max;
    }
    // halfway (within the tolerance) goes to the higher candidate
    const double q = ((upper - val) <= ((val - lower) + (tol * step_abs))) ? upper : lower;
    AWEMGR_API_LOGD("Value %f at index %u rounded to %f (step %f) for control: %s",
                    val, index, q, step_abs, ctl_p->fullname);
    *val_p = q;
    return true;
}

// Integer counterpart of quantize_double()
static bool quantize_int(int64_t *val_p, const awc_ctl_t *ctl_p, unsigned int index, bool *clipped_p)
{
    const int64_t val = *val_p;
    const int64_t min = (int64_t)ctl_p->range.min;
    const int64_t max = (int64_t)ctl_p->range.max;
    int64_t step = (int64_t)ctl_p->range.step;
    if (step < 0)
    {
        step = -step;
    }

    if (val < min)
    {
        AWEMGR_API_LOGD("Value %" PRId64 " at index %u is below the allowed range [%" PRId64 " .. %" PRId64 "] for control: %s. Clipped to %" PRId64,
                        val, index, min, max, ctl_p->fullname, min);
        *val_p = min;
        *clipped_p = true;
        return true;
    }
    if (val > max)
    {
        AWEMGR_API_LOGD("Value %" PRId64 " at index %u is above the allowed range [%" PRId64 " .. %" PRId64 "] for control: %s. Clipped to %" PRId64,
                        val, index, min, max, ctl_p->fullname, max);
        *val_p = max;
        *clipped_p = true;
        return true;
    }
    if (step == 0)
    {
        return false;
    }

    const int64_t rem = (val - min) % step;  // val >= min here, so rem >= 0
    const int64_t lower = val - rem;
    int64_t upper = lower + step;
    if (upper > max)
    {
        upper = max;  // max takes the place of the first grid point above it
    }
    // halfway values go to the higher candidate
    const int64_t q = ((upper - val) <= (val - lower)) ? upper : lower;
    if (q == val)
    {
        return false;  // on the grid or at max: keep the value as given
    }
    AWEMGR_API_LOGD("Value %" PRId64 " at index %u rounded to %" PRId64 " (step %" PRId64 ") for control: %s",
                    val, index, q, step, ctl_p->fullname);
    *val_p = q;
    return true;
}

// The value of a word holding a float and vice versa. A union rather than memcpy: memcpy between
// float and uint32_t objects would mix incompatible types (MISRA rule 21.15)
typedef union
{
    uint32_t word;
    float f;
} word_float_t;

static float word_to_float(uint32_t word)
{
    word_float_t u;
    u.word = word;
    return u.f;
}

static uint32_t float_to_word(float f)
{
    word_float_t u;
    u.f = f;
    return u.word;
}

bool control_value_is_nan(const uint32_t *data_p, unsigned int index, const awc_ctl_t *ctl_p)
{
    return (ctl_p->type == AWC_CTL_FLOAT) && (isnan(word_to_float(data_p[index])) != 0);
}

// The value of a word holding an int32_t (INT32, BOOL, FRACT32, FRACT16) and vice versa
static int32_t word_to_int32(uint32_t word)
{
    int32_t val;
    (void) memcpy(&val, &word, sizeof(val));
    return val;
}

static uint32_t int32_to_word(int32_t val)
{
    uint32_t word;
    (void) memcpy(&word, &val, sizeof(word));
    return word;
}

enum awemgr_rc quantize_value(const uint32_t *in_p, uint32_t *out_p, unsigned int index, const awc_ctl_t *ctl_p,
                              bool *clipped_p)
{
    // start with an exact copy: a value that needs no change is passed on bit by bit
    *out_p = *in_p;

    switch (ctl_p->type)
    {
        case AWC_CTL_BOOL:
        case AWC_CTL_INT32:
        {
            int64_t val = (int64_t)word_to_int32(*in_p);  // BOOL stored as int32_t
            if (quantize_int(&val, ctl_p, index, clipped_p))
            {
                *out_p = int32_to_word((int32_t)val);
            }
            break;
        }

        case AWC_CTL_UINT32:
        {
            int64_t val = (int64_t)*in_p;
            if (quantize_int(&val, ctl_p, index, clipped_p))
            {
                *out_p = (uint32_t)val;
            }
            break;
        }

        case AWC_CTL_FLOAT:
        {
            const float f = word_to_float(*in_p);
            if (isnan(f) != 0)
            {
                AWEMGR_API_LOGE("Value at index %u is not a number for control: %s", index, ctl_p->fullname);
                return awemgr_RC_ERR_INVALID_VAL;
            }
            double val = (double)f;
            if (quantize_double(&val, ctl_p, index, clipped_p))
            {
                *out_p = float_to_word((float)val);
            }
            break;
        }

        case AWC_CTL_FRACT32:
        {
            double val = (double)word_to_int32(*in_p) * FRACT32_LSB;
            if (quantize_double(&val, ctl_p, index, clipped_p))
            {
                *out_p = int32_to_word(double_to_fract32(val));
            }
            break;
        }

        case AWC_CTL_FRACT16:
        {
            double val = (double)word_to_int32(*in_p) * FRACT16_LSB;  // FRACT16 stored as int32_t
            if (quantize_double(&val, ctl_p, index, clipped_p))
            {
                *out_p = int32_to_word(double_to_fract16(val));
            }
            break;
        }

        case AWC_CTL_ENUM:
        default:
            break;  // no range information
    }
    return awemgr_RC_OK;
}

enum awemgr_rc check_value_range(const uint32_t *data_p, unsigned int index, const awc_ctl_t *ctl_p)
{
    // a value matches the range information if quantizing leaves it unchanged; this applies the same
    // tolerances as the default mode and rejects a NaN
    uint32_t out = 0U;
    bool clipped = false;
    if ((quantize_value(&data_p[index], &out, index, ctl_p, &clipped) != awemgr_RC_OK) || (out != data_p[index]))
    {
        AWEMGR_API_LOGE("Value at index %u does not match the range information [%f .. %f], step %f for control: %s",
                        index, ctl_p->range.min, ctl_p->range.max, ctl_p->range.step, ctl_p->fullname);
        return awemgr_RC_ERR_INVALID_VAL;
    }
    return awemgr_RC_OK;
}
