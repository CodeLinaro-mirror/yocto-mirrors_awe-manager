#include "test_fixtures.h"
#include "awe_awc.h"
#include "awemgr_util.h"
#include <cmath>
#include <cstdint>
#include <cstring>

/**
```yaml
- id: itest~AWEMGR.VariableReadWrite~2
  covers: req~AWEMGR.Named_Access~1
  description: Reads and Writes variable values, for scaler and array
```
*/
TEST_F(AweMgrTestFixtureSetGetAWCLoaded, VariableReadWrite) {
	unsigned int response_buffer[10];
	unsigned int nr_words_in_buf;
	enum awemgr_vartype typ;
	ASSERT_EQ(awemgr_control_read(m_ctx, "SourceInt_1.value", response_buffer, 10, &nr_words_in_buf, &typ), awemgr_RC_OK);
	EXPECT_EQ(response_buffer[0], 0xdead);

	// update with new value
	unsigned int new_value = 1;
	ASSERT_EQ(awemgr_control_write(m_ctx, "SourceInt_1.value", 0, &new_value, 1), awemgr_RC_OK);

	// give AWE pumping a little bit
	delay_ms(20);

	// read back from down stream module
	ASSERT_EQ(awemgr_control_read(m_ctx, "SinkInt_1.value", response_buffer, 10, &nr_words_in_buf, &typ), awemgr_RC_OK);
	EXPECT_EQ(response_buffer[0], 1);

	// repeat for an array
	ASSERT_EQ(awemgr_control_read(m_ctx, "SourceInt_10.value", response_buffer, 10, &nr_words_in_buf, &typ), awemgr_RC_OK);
	unsigned int expected[10] = {10, 170, 57005, 0, 0, 0, 0, 10, 170, 57005};
	EXPECT_TRUE(ArraysEqual(response_buffer, expected, 10));

	unsigned int new_values[10] = {0, 0, 2, 2, 4, 4, 6, 6, 4, 2};
	ASSERT_EQ(awemgr_control_write(m_ctx, "SourceInt_10.value", 0, &new_values, 10), awemgr_RC_OK);

	// give AWE pumping a little bit
	delay_ms(20);

	ASSERT_EQ(awemgr_control_read(m_ctx, "SinkInt_10.value", response_buffer, 10, &nr_words_in_buf, &typ), awemgr_RC_OK);
	EXPECT_TRUE(ArraysEqual(response_buffer, new_values, 10));
};


/**
```yaml
- id: itest~AWEMGR.VariableReadPartial~1
  covers: req~AWEMGR.Named_Access~1
  description: Reads only partial sections of a variable.
```
*/
TEST_F(AweMgrTestFixtureSetGetAWCLoaded, VariablePartialRead) {
	unsigned int response_buffer[10];
	unsigned int nr_words_in_buf;
	enum awemgr_vartype typ;
	ASSERT_EQ(awemgr_control_read(m_ctx, "SourceInt_10.value", response_buffer, 10, &nr_words_in_buf, &typ), awemgr_RC_OK);
	unsigned int expected[10] = {10, 170, 57005, 0, 0, 0, 0, 10, 170, 57005};
	EXPECT_TRUE(ArraysEqual(response_buffer, expected, 10));

	ASSERT_EQ(awemgr_control_read_partial(m_ctx, "SourceInt_10.value", 1, 2, &response_buffer[4], 6, &nr_words_in_buf, &typ), awemgr_RC_OK);
	unsigned int expected_partial[10] = {10, 170, 57005, 0, 170, 57005, 0, 10, 170, 57005};
	EXPECT_TRUE(ArraysEqual(response_buffer, expected_partial, 10));
};


/**
```yaml
- id: itest~AWEMGR.VariableReadPartialFail~1
  covers: req~AWEMGR.Named_Access~1
  description: Checks error handling for incorrect partial reads.
```
*/
TEST_F(AweMgrTestFixtureSetGetAWCLoaded, VariablePartialReadFail) {
	unsigned int response_buffer[10] = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 };
	unsigned int nr_words_in_buf;
	enum awemgr_vartype typ;

	// too many words requested
	ASSERT_EQ(awemgr_control_read_partial(m_ctx, "SourceInt_10.value", 0, 222, &response_buffer[4], 6, &nr_words_in_buf, &typ), awemgr_RC_ERR);

	// too high offset
	ASSERT_EQ(awemgr_control_read_partial(m_ctx, "SourceInt_10.value", 222, 10, &response_buffer[4], 6, &nr_words_in_buf, &typ), awemgr_RC_ERR);

	// too many words due to negative number
	ASSERT_EQ(awemgr_control_read_partial(m_ctx, "SourceInt_10.value", 0, -10, &response_buffer[4], 6, &nr_words_in_buf, &typ), awemgr_RC_ERR);

	// too high offset due to negative number
	ASSERT_EQ(awemgr_control_read_partial(m_ctx, "SourceInt_10.value", -222, 10, &response_buffer[4], 6, &nr_words_in_buf, &typ), awemgr_RC_ERR);
};


/**
```yaml
- id: itest~AWEMGR.VariableReadBigBuffer~1
  covers: req~AWEMGR.Named_Access~1
  description: |
    Reads and Writes a variable array of a size bigger than the tuning message buffer.
    It checks how the partial write/reads happen.
```
*/
TEST_F(AweMgrTestFixtureSetGetAWCLoaded, VariableReadBigBuffer) {
	unsigned int response_buffer[2000];
	unsigned int request_buffer[2000];
	unsigned int nr_words_in_buf;
	enum awemgr_vartype typ;

	// first get "original" content
	ASSERT_EQ(awemgr_control_read(m_ctx, "SourceInt_2000.value", response_buffer, 2000, &nr_words_in_buf, &typ), awemgr_RC_OK);
	ASSERT_EQ(nr_words_in_buf, 2000);

	// now copy a multiple of every value into request buffer
	for(int i=0; i < 2000; i++) {
		request_buffer[i] = response_buffer[i] * 2;
	}

	// send request buffer content
	ASSERT_EQ(awemgr_control_write(m_ctx, "SourceInt_2000.value", 0, request_buffer, 2000), awemgr_RC_OK);

	// give AWE pumping a little bit
	delay_ms(20);

	// read back into response buffer
	ASSERT_EQ(awemgr_control_read(m_ctx, "SourceInt_2000.value", response_buffer, 2000, &nr_words_in_buf, &typ), awemgr_RC_OK);

	// original request and response buffer should be the same now
	EXPECT_TRUE(ArraysEqual(response_buffer, request_buffer, 2000));
};


/**
```yaml
- id: itest~AWEMGR.VariableWritePartial~2
  covers: req~AWEMGR.Named_Access~1
  description: Writes parts of the source variable and checks modified buffer in sink variable.
```
*/
TEST_F(AweMgrTestFixtureSetGetAWCLoaded, VariableWritePartial) {
	unsigned int response_buffer[10];
	unsigned int nr_words_in_buf;
	enum awemgr_vartype typ;
	ASSERT_EQ(awemgr_control_read(m_ctx, "SinkInt_10.value", response_buffer, 10, &nr_words_in_buf, &typ), awemgr_RC_OK);
	unsigned int expected[10] = {10, 170, 57005, 0, 0, 0, 0, 10, 170, 57005};
	EXPECT_TRUE(ArraysEqual(response_buffer, expected, 10));

	unsigned int modify_buf[2] = {2, 6};
	ASSERT_EQ(awemgr_control_write(m_ctx, "SourceInt_10.value", 4, modify_buf, 2), awemgr_RC_OK);

	// give AWE pumping a little bit
	delay_ms(20);

	ASSERT_EQ(awemgr_control_read(m_ctx, "SinkInt_10.value", response_buffer, 10, &nr_words_in_buf, &typ), awemgr_RC_OK);
	unsigned int expected_partial[10] = {10, 170, 57005, 0, 2, 6, 0, 10, 170, 57005};
	EXPECT_TRUE(ArraysEqual(response_buffer, expected_partial, 10));
};

/**
```yaml
- id: itest~AWEMGR.VariablePartialWriteFail~1
  covers: req~AWEMGR.Named_Access~1
  description: Checks error handling for incorrect partial reads.
```
*/
TEST_F(AweMgrTestFixtureSetGetAWCLoaded, VariablePartialWriteFail) {
	unsigned int response_buffer[10];
	unsigned int nr_words_in_buf;
	enum awemgr_vartype typ;
	ASSERT_EQ(awemgr_control_read(NULL, "SinkInt_10.value", response_buffer, 10, &nr_words_in_buf, &typ), awemgr_RC_ERR);
	ASSERT_EQ(awemgr_control_read(NULL, "WrongName", response_buffer, 10, &nr_words_in_buf, &typ), awemgr_RC_ERR);
	ASSERT_EQ(awemgr_control_read(m_ctx, "SinkInt_10.value", response_buffer, 10, &nr_words_in_buf, &typ), awemgr_RC_OK);
	unsigned int expected[10] = {10, 170, 57005, 0, 0, 0, 0, 10, 170, 57005};
	EXPECT_TRUE(ArraysEqual(response_buffer, expected, 10));

	unsigned int modify_buf[2] = {0xaffe, 0xdead};
	ASSERT_EQ(awemgr_control_write(NULL, "SourceInt_10.value", 0, modify_buf, 1), awemgr_RC_ERR);
	ASSERT_EQ(awemgr_control_write(m_ctx, "Wrong Name", 0, modify_buf, 1), awemgr_RC_ERR);
	ASSERT_EQ(awemgr_control_write(m_ctx, "SourceInt_10.value", 9, modify_buf, 2), awemgr_RC_ERR);

	ASSERT_EQ(awemgr_control_write(m_ctx, "SourceInt_10.value", 12, modify_buf, 2), awemgr_RC_ERR);
};


/**
```yaml
- id: itest~AWEMGR.VariableReadWriteSetMask~2
  covers: req~AWEMGR.Named_Access~1
  description: |
    Checks that variables of modules that are written to, do not change the output until the last
    buffer content has been sent.
```
*/
TEST_F(AweMgrTestFixtureSetGetAWCLoaded, VariableReadWriteSetMask) {
	unsigned int response_buffer[512];
	unsigned int nr_words_in_buf;
	enum awemgr_vartype typ;
	ASSERT_EQ(awemgr_control_read(m_ctx, "MixerFract.nonZeroGainFract32", response_buffer, 512, &nr_words_in_buf, &typ), awemgr_RC_OK);
    unsigned int expected_zero[512] = {0};
    EXPECT_TRUE(ArraysEqual(expected_zero, response_buffer, 512));

	// update gain values of mixer
	float new_values[512];
	for (int x=0; x<512; x++)
		new_values[x] = 2.0f; // awc index file has step size set as 2.0

	// the whole buffer is being written in 2 tune packages, the first will not contain the mask information
	//   TX:    0 : 0x0108003d, 0x0753a00c, 0x00000000, 0x00000000, 0x00000102, ...
	// but the second will:
	//   TX:    0 : 0x0104003d, 0x0753a00c, 0x00000102, 0x00001000, 0x000000fe, ...
	// and will call the SetFunction which will update nonZeroGainFract32
	ASSERT_EQ(awemgr_control_write(m_ctx, "MixerFract.gain", 0, new_values, 512), awemgr_RC_OK);

	// this should immediately be updated
	ASSERT_EQ(awemgr_control_read(m_ctx, "MixerFract.nonZeroGainFract32", response_buffer, 512, &nr_words_in_buf, &typ), awemgr_RC_OK);

	// give AWE pumping a little bit
	delay_ms(10);

	ASSERT_EQ(awemgr_control_read(m_ctx, "SinkFract_MixOut.value", response_buffer, 32, &nr_words_in_buf, &typ), awemgr_RC_OK);
	EXPECT_FALSE(ArraysEqual(expected_zero, response_buffer, 32));
};

/**
```yaml
- id: itest~AWEMGR.WriteQuantizedRange~1
  covers: req~AWEMGR.ControlRangeCheck~2
  description: |
    Writes values outside the range or between two steps (default mode 'quantize') and reads back
    the clipped and rounded values, for scalars, arrays and a value in the second tuning packet
    of a large array. Checks that the caller's data is not modified, that the clipped values of
    one write are reported in a single warning, and that NaN is rejected.
```
*/
TEST_F(AweMgrTestFixtureSetGetAWCLoaded, WriteQuantizedRange) {
	unsigned int nr_words = 0;
	enum awemgr_vartype typ;

	// scalar INT, range -1 .. 1, step 1: clipped
	int32_t int_value = 2;
	int32_t int_read = 0;
	ASSERT_EQ(awemgr_control_write(m_ctx, "SourceInt_1.value", 0, &int_value, 1), awemgr_RC_OK);
	ASSERT_EQ(awemgr_control_read(m_ctx, "SourceInt_1.value", &int_read, 1, &nr_words, &typ), awemgr_RC_OK);
	EXPECT_EQ(int_read, 1);
	EXPECT_EQ(int_value, 2);  // caller's data unchanged

	// INT array, range -6 .. 6, step 2: 5 is halfway between 4 and 6 and goes up, -7 is clipped
	int32_t int_array[10] = {0, 5, -3, 0, 0, 0, 0, 0, 0, -7};
	int32_t int_array_read[10] = {0};
	ASSERT_EQ(awemgr_control_write(m_ctx, "SourceInt_10.value", 0, int_array, 10), awemgr_RC_OK);
	ASSERT_EQ(awemgr_control_read(m_ctx, "SourceInt_10.value", int_array_read, 10, &nr_words, &typ), awemgr_RC_OK);
	EXPECT_EQ(int_array_read[1], 6);
	EXPECT_EQ(int_array_read[2], -2);
	EXPECT_EQ(int_array_read[9], -6);
	EXPECT_EQ(int_array[1], 5);  // caller's data unchanged

	// scalar FRACT32, range -0.5 .. 0.5, step 0.1: clipped
	int32_t fract_value = float_to_fract32(-0.6f);
	int32_t fract_read = 0;
	ASSERT_EQ(awemgr_control_write(m_ctx, "MixerFract.nonZeroGainFract32", 0, &fract_value, 1), awemgr_RC_OK);
	ASSERT_EQ(awemgr_control_read_partial(m_ctx, "MixerFract.nonZeroGainFract32", 0, 1, &fract_read, 1, &nr_words, &typ), awemgr_RC_OK);
	EXPECT_EQ(fract_read, INT32_MIN / 2);  // -0.5

	// FLOAT array of 512 values (2 tuning packets), range -20 .. 20, step 2
	static float gain[512];
	static float gain_read[512];
	for (int i = 0; i < 512; i++)
		gain[i] = 0.0f;
	gain[3] = 30.0f;     // clipped to 20
	gain[4] = 11.5f;     // rounded to 12
	gain[5] = -11.0f;    // halfway between -12 and -10, goes up to -10
	gain[400] = 3.1f;    // second tuning packet: rounded to 4
	gain[401] = -25.0f;  // second tuning packet: clipped to -20
	{
		// the clipped values of both tuning packets are reported in a single warning
		ScopedStdoutCapture capture;
		ASSERT_EQ(awemgr_control_write(m_ctx, "MixerFract.gain", 0, gain, 512), awemgr_RC_OK);
		std::string output = capture.GetOutput();
		EXPECT_NE(output.find("2 of 512 values clipped"), std::string::npos) << output;
		EXPECT_EQ(output.find("values clipped"), output.rfind("values clipped")) << output;
	}
	ASSERT_EQ(awemgr_control_read(m_ctx, "MixerFract.gain", gain_read, 512, &nr_words, &typ), awemgr_RC_OK);
	EXPECT_EQ(gain_read[3], 20.0f);
	EXPECT_EQ(gain_read[4], 12.0f);
	EXPECT_EQ(gain_read[5], -10.0f);
	EXPECT_EQ(gain_read[400], 4.0f);
	EXPECT_EQ(gain_read[401], -20.0f);
	EXPECT_EQ(gain[4], 11.5f);  // caller's data unchanged

	// NaN can't be clipped: rejected, nothing written
	float nan_array[2] = {2.0f, std::nanf("")};
	EXPECT_EQ(awemgr_control_write(m_ctx, "MixerFract.gain", 0, nan_array, 2), awemgr_RC_ERR_INVALID_VAL);
	ASSERT_EQ(awemgr_control_read_partial(m_ctx, "MixerFract.gain", 0, 1, gain_read, 1, &nr_words, &typ), awemgr_RC_OK);
	EXPECT_EQ(gain_read[0], 0.0f);
};

/**
```yaml
- id: itest~AWEMGR.WriteInvalidRangeStrict~1
  covers: req~AWEMGR.ControlRangeCheckStrictMode~1
  description: |
    With mgr.api.range_check.mode=strict, writes values outside the range or not matching the
    step, and a float NaN, and expects error codes with nothing written.
```
*/
TEST_F(AweMgrTestFixtureSetGetAWCLoaded, WriteInvalidRangeStrict) {

	awemgr_config_set(cfg_p, CFG_MGR_RANGECHECK_MODE, CFG_VAL_RANGECHECK_STRICT);

	// check scalar INT value
	unsigned int int_value = 2;
	ASSERT_EQ(awemgr_control_write(m_ctx, "SourceInt_1.value", 0, (void *)&int_value, 1), awemgr_RC_ERR_INVALID_VAL);

	// check scalar fract value
	float f_value = -0.6f;
	int32_t fract_value = float_to_fract32(f_value);
	ASSERT_EQ(awemgr_control_write(m_ctx, "MixerFract.nonZeroGainFract32", 0, &fract_value, 1), awemgr_RC_ERR_INVALID_VAL);

	// check float value in array out of range
	float f_array_outofrange[10] = {0, 0, 0, 30, 0, 0, 0, 0, 0, 0};  // only values allowed -20 - 20; with 2.0 steps
	ASSERT_EQ(awemgr_control_write(m_ctx, "MixerFract.gain", 0, &f_array_outofrange, 10), awemgr_RC_ERR_INVALID_VAL);

	// check INT value in
	unsigned int int_array[10] = {0, 5, 0, 0, 0, 0, 0, 0, 0, 0};  // only even values allowed, -6 - 6 with step 2
	ASSERT_EQ(awemgr_control_write(m_ctx, "SourceInt_10.value", 0, (void *)&int_array, 10), awemgr_RC_ERR_INVALID_VAL);

	// check incorrect step
	float f_array_wrong_step[10] = {0, 0, 0, 11.5, 0, 0, 0, 0, 0, 0};  // only values allowed -20 - 20; with 2.0 steps
	ASSERT_EQ(awemgr_control_write(m_ctx, "MixerFract.gain", 0, &f_array_wrong_step, 10), awemgr_RC_ERR_INVALID_VAL);

	// NaN: rejected, nothing written
	float gain_read[1] = {1.0f};
	unsigned int nr_words = 0;
	awemgr_vartype typ;
	float nan_array[2] = {2.0f, std::nanf("")};
	EXPECT_EQ(awemgr_control_write(m_ctx, "MixerFract.gain", 0, nan_array, 2), awemgr_RC_ERR_INVALID_VAL);
	ASSERT_EQ(awemgr_control_read_partial(m_ctx, "MixerFract.gain", 0, 1, gain_read, 1, &nr_words, &typ), awemgr_RC_OK);
	EXPECT_EQ(gain_read[0], 0.0f);
};

/**
```yaml
- id: itest~AWEMGR.WriteInvalidRangeCheckOff~1
  covers: req~AWEMGR.ControlRangeCheckArraysSetting~1
  description: Disables range check and writes non-allowed value without getting an error.
```
*/
TEST_F(AweMgrTestFixtureSetGetAWCLoaded, WriteInvalidRangeCheckOff) {

	awemgr_config_set(cfg_p, CFG_MGR_RANGECHECK_ENABLED, "false");

	unsigned int int_value = 2;
	ASSERT_EQ(awemgr_control_write(m_ctx, "SourceInt_1.value", 0, (void *)&int_value, 1), awemgr_RC_OK);

}

/* ****************************************************************************
 * quantize_value(): unit tests, no AWE server needed
 * ***************************************************************************/

// quantize_value() works on 32 bit words: passes a value of any 32 bit type as such a word
template <typename T>
static enum awemgr_rc quantize_word(const T *in_p, T *out_p, const awc_ctl_t *ctl_p, bool *clipped_p = nullptr)
{
	static_assert(sizeof(T) == sizeof(uint32_t), "control values are 32 bit words");
	uint32_t in_word, out_word = 0;
	memcpy(&in_word, in_p, sizeof(in_word));
	bool clipped = false;
	enum awemgr_rc rc = quantize_value(&in_word, &out_word, 0, ctl_p, &clipped);
	memcpy(out_p, &out_word, sizeof(out_word));
	if (clipped_p != nullptr)
		*clipped_p = clipped;
	return rc;
}

// check_value_range() works on 32 bit words: checks data[index] of any 32 bit type
template <typename T>
static enum awemgr_rc check_range(const T *data, unsigned int index, const awc_ctl_t *ctl_p)
{
	static_assert(sizeof(T) == sizeof(uint32_t), "control values are 32 bit words");
	uint32_t word;
	memcpy(&word, &data[index], sizeof(word));
	return check_value_range(&word, 0, ctl_p);
}

static float quantize_float(awc_ctl_t *ctl_p, float in)
{
	float out = 0.0f;
	EXPECT_EQ(quantize_word(&in, &out, ctl_p), awemgr_RC_OK);
	return out;
}

static int64_t quantize_int(awc_ctl_t *ctl_p, int32_t in)
{
	int32_t out = 0;
	EXPECT_EQ(quantize_word(&in, &out, ctl_p), awemgr_RC_OK);
	return out;
}

static uint32_t float_bits(float f)
{
	uint32_t bits;
	memcpy(&bits, &f, sizeof(bits));
	return bits;
}

/**
```yaml
- id: itest~AWEMGR.QuantizeFloat~1
  covers: req~AWEMGR.ControlRangeCheck~2
  description: |
    Quantizes float values: the ticket case (VolumeControl gain -90 .. 0, step 0.1), halfway
    values going to the higher grid point despite float32 representation errors, values on the
    grid passed unchanged bit by bit, clipping including +-Inf, and NaN rejected.
```
*/
TEST(QuantizeValue, Float)
{
	awc_ctl_t ctl;
	ctl.fullname = (char*)"Volume.gain"; ctl.type = AWC_CTL_FLOAT;
	ctl.range = {0.0, -90.0, 0.0, 0.1};

	// between two steps: nearest grid point
	EXPECT_EQ(quantize_float(&ctl, -0.849f), -0.8f);
	EXPECT_EQ(quantize_float(&ctl, -0.851f), -0.9f);
	EXPECT_EQ(quantize_float(&ctl, -0.83f), -0.8f);
	EXPECT_EQ(quantize_float(&ctl, -0.87f), -0.9f);

	// halfway: up, although float32(-0.85) is slightly below the middle
	EXPECT_EQ(quantize_float(&ctl, -0.85f), -0.8f);
	EXPECT_EQ(quantize_float(&ctl, -0.05f), 0.0f);
	EXPECT_EQ(quantize_float(&ctl, -89.95f), -89.9f);
	EXPECT_EQ(quantize_float(&ctl, -45.05f), -45.0f);

	// on the grid: unchanged bit by bit, also for values not exact in binary
	const float on_grid[] = {-0.8f, -0.9f, -0.1f, -45.3f, -90.0f, 0.0f};
	for (float v : on_grid)
		EXPECT_EQ(float_bits(quantize_float(&ctl, v)), float_bits(v)) << "value " << v;

	// clipping
	EXPECT_EQ(quantize_float(&ctl, 0.04f), 0.0f);
	EXPECT_EQ(quantize_float(&ctl, 3.0f), 0.0f);
	EXPECT_EQ(quantize_float(&ctl, -100.0f), -90.0f);
	EXPECT_EQ(quantize_float(&ctl, INFINITY), 0.0f);
	EXPECT_EQ(quantize_float(&ctl, -INFINITY), -90.0f);

	// NaN
	float nan_in = std::nanf("");
	float out = 0.0f;
	EXPECT_EQ(quantize_word(&nan_in, &out, &ctl), awemgr_RC_ERR_INVALID_VAL);

	// step 0: clipping only
	ctl.range = {0.0, -1.0, 1.0, 0.0};
	EXPECT_EQ(quantize_float(&ctl, 0.123f), 0.123f);
	EXPECT_EQ(quantize_float(&ctl, 1.5f), 1.0f);

	// negative step behaves like a positive one
	ctl.range = {0.0, -20.0, 20.0, -2.0};
	EXPECT_EQ(quantize_float(&ctl, 11.5f), 12.0f);
	EXPECT_EQ(quantize_float(&ctl, -11.0f), -10.0f);
}

/**
```yaml
- id: itest~AWEMGR.QuantizeFloatParsedRange~1
  covers: req~AWEMGR.ControlRangeCheck~2
  description: |
    Quantizes float values with range information read by the AWC parser (VolumeControl gain
    -90 .. 0, step 0.1): values on the grid far from min stay unchanged, values between two
    steps and halfway values go to the expected grid point.
```
*/
TEST(QuantizeValue, FloatParsedRange)
{
	void *awc = awc_init(TEST_DATA_DIR "/range_awc_file.txt");
	ASSERT_TRUE(awc != NULL);
	awc_ctl_t *ctl_p = awc_get_control_from_awc(awc, "Volume.gain");
	ASSERT_TRUE(ctl_p != NULL);

	// on the grid, about 900 steps away from min: unchanged bit by bit
	const float on_grid[] = {-0.8f, -0.1f, -45.3f, -89.9f, 0.0f};
	for (float v : on_grid)
		EXPECT_EQ(float_bits(quantize_float(ctl_p, v)), float_bits(v)) << "value " << v;

	EXPECT_EQ(quantize_float(ctl_p, -0.85f), -0.8f);
	EXPECT_EQ(quantize_float(ctl_p, -0.83f), -0.8f);
	EXPECT_EQ(quantize_float(ctl_p, -0.05f), 0.0f);

	ASSERT_EQ(awc_uninit(&awc), E_AWC_SUCCESS);
}

/**
```yaml
- id: itest~AWEMGR.QuantizeClipTolerance~1
  covers: req~AWEMGR.ControlRangeCheck~2
  description: |
    A value outside [min .. max] by no more than the representation error of its type (the
    FRACT32 or float value closest to a limit) is kept as given and not reported as clipped;
    a value further outside is clipped.
```
*/
TEST(QuantizeValue, ClipTolerance)
{
	awc_ctl_t ctl;
	bool clipped = true;

	// FRACT32: the closest Q1.31 value to 0.1 is 214748365, slightly above 0.1
	ctl.fullname = (char*)"Fract32Ctrl"; ctl.type = AWC_CTL_FRACT32;
	ctl.range = {0.0, -0.1, 0.1, 0.0};
	int32_t fract_in = (int32_t)llround(0.1 * 2147483648.0), fract_out = 0;
	ASSERT_EQ(fract_in, 214748365);
	EXPECT_EQ(quantize_word(&fract_in, &fract_out, &ctl, &clipped), awemgr_RC_OK);
	EXPECT_EQ(fract_out, fract_in);
	EXPECT_FALSE(clipped);
	fract_in = -fract_in;  // same below min
	EXPECT_EQ(quantize_word(&fract_in, &fract_out, &ctl, &clipped), awemgr_RC_OK);
	EXPECT_EQ(fract_out, fract_in);
	EXPECT_FALSE(clipped);
	fract_in = 214748365 + 1;  // 1.2 LSB above max: not the closest value, clipped
	EXPECT_EQ(quantize_word(&fract_in, &fract_out, &ctl, &clipped), awemgr_RC_OK);
	EXPECT_EQ(fract_out, 214748365);
	EXPECT_TRUE(clipped);

	// float: 0.1f is slightly above the double max 0.1
	ctl.fullname = (char*)"FloatCtrl"; ctl.type = AWC_CTL_FLOAT;
	ctl.range = {0.0, -1.0, 0.1, 0.0};
	float f_in = 0.1f, f_out = 0.0f;
	EXPECT_EQ(quantize_word(&f_in, &f_out, &ctl, &clipped), awemgr_RC_OK);
	EXPECT_EQ(float_bits(f_out), float_bits(f_in));
	EXPECT_FALSE(clipped);
	f_in = 0.1001f;
	EXPECT_EQ(quantize_word(&f_in, &f_out, &ctl, &clipped), awemgr_RC_OK);
	EXPECT_EQ(f_out, 0.1f);
	EXPECT_TRUE(clipped);
}

/**
```yaml
- id: itest~AWEMGR.QuantizeMaxOffGrid~1
  covers: req~AWEMGR.ControlRangeCheck~2
  description: |
    When max is not on the step grid, max stays allowed and takes the place of the first grid
    point above it (float and integer).
```
*/
TEST(QuantizeValue, MaxOffGrid)
{
	awc_ctl_t ctl;
	ctl.fullname = (char*)"OffGrid"; ctl.type = AWC_CTL_FLOAT;
	ctl.range = {0.0, 0.0, 1.0, 0.3};  // grid 0, 0.3, 0.6, 0.9 and max 1.0
	EXPECT_EQ(quantize_float(&ctl, 1.0f), 1.0f);
	EXPECT_EQ(quantize_float(&ctl, 0.95f), 1.0f);  // halfway between 0.9 and 1.0
	EXPECT_EQ(quantize_float(&ctl, 0.94f), 0.9f);
	EXPECT_EQ(quantize_float(&ctl, 1.2f), 1.0f);

	ctl.type = AWC_CTL_INT32;
	ctl.range = {0.0, 0.0, 10.0, 3.0};  // grid 0, 3, 6, 9 and max 10
	EXPECT_EQ(quantize_int(&ctl, 10), 10);
	EXPECT_EQ(quantize_int(&ctl, 9), 9);
	EXPECT_EQ(quantize_int(&ctl, 8), 9);
	EXPECT_EQ(quantize_int(&ctl, 11), 10);
}

/**
```yaml
- id: itest~AWEMGR.QuantizeInt~1
  covers: req~AWEMGR.ControlRangeCheck~2
  description: |
    Quantizes INT32, UINT32 and BOOL values: rounding to the step grid anchored at min (halfway
    goes up), clipping, step 0.
```
*/
TEST(QuantizeValue, Int)
{
	awc_ctl_t ctl;
	ctl.fullname = (char*)"IntCtrl"; ctl.type = AWC_CTL_INT32;

	ctl.range = {0.0, -6.0, 6.0, 2.0};
	EXPECT_EQ(quantize_int(&ctl, 5), 6);    // halfway: up
	EXPECT_EQ(quantize_int(&ctl, -5), -4);  // halfway: up
	EXPECT_EQ(quantize_int(&ctl, 4), 4);
	EXPECT_EQ(quantize_int(&ctl, 7), 6);
	EXPECT_EQ(quantize_int(&ctl, -100), -6);

	ctl.type = AWC_CTL_UINT32;
	ctl.range = {1.0, 1.0, 10.0, 3.0};  // grid 1, 4, 7, 10
	uint32_t in = 0, out = 99;
	EXPECT_EQ(quantize_word(&in, &out, &ctl), awemgr_RC_OK);
	EXPECT_EQ(out, 1u);  // clipped
	in = 2;
	EXPECT_EQ(quantize_word(&in, &out, &ctl), awemgr_RC_OK);
	EXPECT_EQ(out, 1u);
	in = 3;
	EXPECT_EQ(quantize_word(&in, &out, &ctl), awemgr_RC_OK);
	EXPECT_EQ(out, 4u);
	in = 4000000000u;  // above INT32_MAX, still handled as unsigned
	EXPECT_EQ(quantize_word(&in, &out, &ctl), awemgr_RC_OK);
	EXPECT_EQ(out, 10u);

	ctl.type = AWC_CTL_BOOL;
	ctl.range = {0.0, 0.0, 1.0, 1.0};
	EXPECT_EQ(quantize_int(&ctl, 5), 1);
	EXPECT_EQ(quantize_int(&ctl, -1), 0);

	ctl.type = AWC_CTL_INT32;
	ctl.range = {0.0, 0.0, 10.0, 0.0};
	EXPECT_EQ(quantize_int(&ctl, 7), 7);
	EXPECT_EQ(quantize_int(&ctl, 11), 10);
}

/**
```yaml
- id: itest~AWEMGR.QuantizeFract~1
  covers: req~AWEMGR.ControlRangeCheck~2
  description: |
    Quantizes FRACT32 and FRACT16 values in their fixed-point representation, including a max
    of 1.0 that is not representable.
```
*/
TEST(QuantizeValue, Fract)
{
	awc_ctl_t ctl;
	ctl.fullname = (char*)"Fract32Ctrl"; ctl.type = AWC_CTL_FRACT32;
	ctl.range = {0.0, -0.5, 0.5, 0.1};

	int32_t in = INT32_MIN / 4;  // -0.25: halfway between -0.3 and -0.2
	int32_t out = 0;
	EXPECT_EQ(quantize_word(&in, &out, &ctl), awemgr_RC_OK);
	EXPECT_EQ(out, (int32_t)llround(-0.2 * 2147483648.0));

	in = (int32_t)llround(0.31 * 2147483648.0);
	EXPECT_EQ(quantize_word(&in, &out, &ctl), awemgr_RC_OK);
	EXPECT_EQ(out, (int32_t)llround(0.3 * 2147483648.0));

	in = float_to_fract32(0.3f);  // within a few LSB of the grid point: unchanged
	EXPECT_EQ(quantize_word(&in, &out, &ctl), awemgr_RC_OK);
	EXPECT_EQ(out, in);

	in = INT32_MAX;  // ~1.0: clipped to 0.5
	EXPECT_EQ(quantize_word(&in, &out, &ctl), awemgr_RC_OK);
	EXPECT_EQ(out, INT32_MAX / 2 + 1);

	ctl.fullname = (char*)"Fract16Ctrl"; ctl.type = AWC_CTL_FRACT16;
	ctl.range = {0.0, -1.0, 1.0, 0.25};
	in = (int32_t)llround(0.9 * 32768.0);  // nearest is 1.0, stored as the largest Q15 value
	EXPECT_EQ(quantize_word(&in, &out, &ctl), awemgr_RC_OK);
	EXPECT_EQ(out, 32767);
	in = (int32_t)llround(0.3 * 32768.0);
	EXPECT_EQ(quantize_word(&in, &out, &ctl), awemgr_RC_OK);
	EXPECT_EQ(out, 8192);  // 0.25
}

/**
```yaml
- id: itest~AWEMGR.FloatToFractConversion~1
  covers: req~AWEMGR.FixedPointConversion~1
  description: |
    Converts float to FRACT32 and FRACT16 at and beyond the limits of the format: 1.0 and above
    saturate to the largest value (no overflow), -1.0 and below to -1.0, NaN gives 0, and values
    in between are rounded to the nearest LSB.
```
*/
TEST(FixedPointConversion, FloatToFract)
{
	EXPECT_EQ(float_to_fract32(1.0f), INT32_MAX);
	EXPECT_EQ(float_to_fract32(2.0f), INT32_MAX);
	EXPECT_EQ(float_to_fract32(INFINITY), INT32_MAX);
	EXPECT_EQ(float_to_fract32(-1.0f), INT32_MIN);
	EXPECT_EQ(float_to_fract32(-2.0f), INT32_MIN);
	EXPECT_EQ(float_to_fract32(-INFINITY), INT32_MIN);
	EXPECT_EQ(float_to_fract32(std::nanf("")), 0);
	EXPECT_EQ(float_to_fract32(0.5f), 1 << 30);
	EXPECT_EQ(float_to_fract32(-0.25f), -(1 << 29));
	EXPECT_EQ(float_to_fract32(0.0f), 0);
	EXPECT_EQ(float_to_fract32(1.5f / 2147483648.0f), 2);  // 1.5 LSB rounds to 2

	EXPECT_EQ(float_to_fract16(1.0f), 32767);
	EXPECT_EQ(float_to_fract16(2.0f), 32767);
	EXPECT_EQ(float_to_fract16(-1.0f), -32768);
	EXPECT_EQ(float_to_fract16(-2.0f), -32768);
	EXPECT_EQ(float_to_fract16(std::nanf("")), 0);
	EXPECT_EQ(float_to_fract16(0.5f), 16384);
	EXPECT_EQ(float_to_fract16(0.1f), 3277);  // 3276.8 rounds to 3277
}

/**
```yaml
- id: itest~AWEMGR.Int32RangeCheck~1
  covers: req~AWEMGR.ControlRangeCheckStrictMode~1
  description: Checks range checking on int32 data types.
```
*/
TEST(CheckValueRange, Int32)
{
    // Case 1: default min/max=0, step=2
    awc_ctl_t ctl;
    ctl.fullname = (char*)"IntCtrl";
    ctl.type = AWC_CTL_INT32;
    ctl.range = {0, 0, 0, 2}; // min=0, max=0, step=2

    int32_t data1[] = {0, 2, -2, 10};
    // Only 0 is valid for min=max=0
    EXPECT_EQ(check_range(data1, 0, &ctl), awemgr_RC_OK);
    EXPECT_EQ(check_range(data1, 1, &ctl), awemgr_RC_ERR_INVALID_VAL);
    EXPECT_EQ(check_range(data1, 2, &ctl), awemgr_RC_ERR_INVALID_VAL);

    // Case 2: positive range 0..10, step=2
    ctl.range = {0, 0, 10, 2};
    int32_t data2[] = {0, 2, 4, 10, 11};
    EXPECT_EQ(check_range(data2, 0, &ctl), awemgr_RC_OK);
    EXPECT_EQ(check_range(data2, 1, &ctl), awemgr_RC_OK);
    EXPECT_EQ(check_range(data2, 3, &ctl), awemgr_RC_OK);
    EXPECT_EQ(check_range(data2, 4, &ctl), awemgr_RC_ERR_INVALID_VAL); // 11 out of range

    // Case 3: negative range -10..0, step=2
    ctl.range = {0, -10, 0, 2};
    int32_t data3[] = {-10, -8, -2, 0, 1};
    EXPECT_EQ(check_range(data3, 0, &ctl), awemgr_RC_OK);
    EXPECT_EQ(check_range(data3, 3, &ctl), awemgr_RC_OK);
    EXPECT_EQ(check_range(data3, 4, &ctl), awemgr_RC_ERR_INVALID_VAL); // 1 not aligned to step

    // Case 4: mixed negative/positive range -5..5, step=1
    ctl.range = {0, -5, 5, 1};
    int32_t data4[] = {-5, 0, 5, 6, -6};
    EXPECT_EQ(check_range(data4, 0, &ctl), awemgr_RC_OK);
    EXPECT_EQ(check_range(data4, 1, &ctl), awemgr_RC_OK);
    EXPECT_EQ(check_range(data4, 2, &ctl), awemgr_RC_OK);
    EXPECT_EQ(check_range(data4, 3, &ctl), awemgr_RC_ERR_INVALID_VAL); // 6 > max
    EXPECT_EQ(check_range(data4, 4, &ctl), awemgr_RC_ERR_INVALID_VAL); // -6 < min

    // Case 5: step=0 (any value within min/max allowed)
    ctl.range = {0, 0, 10, 0};
    int32_t data5[] = {0, 1, 5, 10, 11};
    EXPECT_EQ(check_range(data5, 0, &ctl), awemgr_RC_OK);
    EXPECT_EQ(check_range(data5, 3, &ctl), awemgr_RC_OK);
    EXPECT_EQ(check_range(data5, 4, &ctl), awemgr_RC_ERR_INVALID_VAL); // 11 > max
}

/**
```yaml
- id: itest~AWEMGR.UInt32RangeCheck~1
  covers: req~AWEMGR.ControlRangeCheckStrictMode~1
  description: Checks range checking on uint32 data types.
```
*/
TEST(CheckValueRange, UInt32)
{
    awc_ctl_t ctl;
    ctl.fullname = (char*)"UIntCtrl";
    ctl.type = AWC_CTL_UINT32;

    // Case 1: default=0, min=0, max=0, step=2
    ctl.range = {0, 0, 0, 2}; // default=0, min=0, max=0, step=2
    uint32_t data1[] = {0, 2, 10};
    EXPECT_EQ(check_range(data1, 0, &ctl), awemgr_RC_OK);   // 0 ok
    EXPECT_EQ(check_range(data1, 1, &ctl), awemgr_RC_ERR_INVALID_VAL); // 2 > max

    // Case 2: default=0, min=0, max=10, step=2
    ctl.range = {0, 0, 10, 2};
    uint32_t data2[] = {0, 2, 4, 10, 11};
    EXPECT_EQ(check_range(data2, 0, &ctl), awemgr_RC_OK);
    EXPECT_EQ(check_range(data2, 1, &ctl), awemgr_RC_OK);
    EXPECT_EQ(check_range(data2, 3, &ctl), awemgr_RC_OK); // 10 aligned to step

    // Case 3: default=1, min=1, max=10, step=3
    ctl.range = {1, 1, 10, 3}; // default=1
    uint32_t data4[] = {1, 4, 7, 10, 2};
    EXPECT_EQ(check_range(data4, 0, &ctl), awemgr_RC_OK); // 1 aligned
    EXPECT_EQ(check_range(data4, 1, &ctl), awemgr_RC_OK); // 4 aligned
    EXPECT_EQ(check_range(data4, 2, &ctl), awemgr_RC_OK); // 7 aligned
    EXPECT_EQ(check_range(data4, 3, &ctl), awemgr_RC_OK); // 10 aligned
    EXPECT_EQ(check_range(data4, 4, &ctl), awemgr_RC_ERR_INVALID_VAL); // 2 not aligned
}

/**
```yaml
- id: itest~AWEMGR.FloatRangeCheck~1
  covers: req~AWEMGR.ControlRangeCheckStrictMode~1
  description: Checks range checking on float data types.
```
*/
TEST(CheckValueRange, Float)
{
	awc_ctl_t ctl;
	ctl.fullname = (char*)"FloatCtrl"; ctl.type = AWC_CTL_FLOAT;
	ctl.range = {0.0, 0.0, 1.0, 0.1};

    float data[] = {0.0f, 0.1f, 0.2f, 0.15f};
    EXPECT_EQ(check_range(data, 0, &ctl), awemgr_RC_OK);
    EXPECT_EQ(check_range(data, 3, &ctl), awemgr_RC_ERR_INVALID_VAL);
}

/**
```yaml
- id: itest~AWEMGR.Fract32RangeCheck~1
  covers: req~AWEMGR.ControlRangeCheckStrictMode~1
  description: Checks range checking on fract32 data types.
```
*/
TEST(CheckValueRange, Fract32)
{
	awc_ctl_t ctl;
	ctl.fullname = (char*)"Fract32Ctrl"; ctl.type = AWC_CTL_FRACT32;
	ctl.range = {0.0, 0.0, 1.0, 0.1};
    int32_t data[] = {0, float_to_fract32(0.1f), 2147483647}; // 0.0, ~0.1, ~1.0
    EXPECT_EQ(check_range(data, 0, &ctl), awemgr_RC_OK);
    EXPECT_EQ(check_range(data, 1, &ctl), awemgr_RC_OK);
    EXPECT_EQ(check_range(data, 2, &ctl), awemgr_RC_OK);
}

/**
```yaml
- id: itest~AWEMGR.Fract16RangeCheck~1
  covers: req~AWEMGR.ControlRangeCheckStrictMode~1
  description: Checks range checking on fract16 data types.
```
*/
TEST(CheckValueRange, Fract16)
{
	awc_ctl_t ctl;
	ctl.fullname = (char*)"Fract16Ctrl"; ctl.type = AWC_CTL_FRACT16;
	ctl.range = {0.0, 0.0, 1.0, 0.1};
    int32_t data[] = {0, float_to_fract16(0.1f), 32768}; // 0.0, ~0.1, 1.0
    EXPECT_EQ(check_range(data, 0, &ctl), awemgr_RC_OK);
    EXPECT_EQ(check_range(data, 1, &ctl), awemgr_RC_OK);
    EXPECT_EQ(check_range(data, 2, &ctl), awemgr_RC_OK);
}

TEST(CheckValueRange, Fract32_AlignmentAndRangeErrors)
{
	awc_ctl_t ctl;
	ctl.fullname = (char*)"Fract32Ctrl"; ctl.type = AWC_CTL_FRACT32;
	ctl.range = {0.0, 0.0, 0.9, 0.1};
    int32_t data_valid[] = {0, 214748365, 429496731, float_to_fract32(0.9f)};
    int32_t data_step_error = 107374182;   // ~0.05, misaligned to 0.1
	int32_t data_range_error = static_cast<int32_t>(2147483647); // maximum valid

    // Valid values
    for (int i = 0; i < 4; ++i)
        EXPECT_EQ(check_range(data_valid, i, &ctl), awemgr_RC_OK);

    // Step misalignment
    EXPECT_EQ(check_range(&data_step_error, 0, &ctl), awemgr_RC_ERR_INVALID_VAL);

    // Range violation
    EXPECT_EQ(check_range(&data_range_error, 0, &ctl), awemgr_RC_ERR_INVALID_VAL);
}

TEST(CheckValueRange, Fract16_AlignmentAndRangeErrors)
{
	awc_ctl_t ctl;
	ctl.fullname = (char*)"Fract16Ctrl"; ctl.type = AWC_CTL_FRACT16;
	ctl.range = {0.0, 0.0, 1.0, 0.1};

    // 0.0, ~0.1, ~0.2, ~1.0
    int32_t data_valid[] = {0, 3277, 6554, 32768};
    int32_t data_step_error[] = {1638};  // ~0.05
    int32_t data_range_error[] = {32769}; // >1.0

    // Valid values
    for (int i = 0; i < 4; ++i)
        EXPECT_EQ(check_range(data_valid, i, &ctl), awemgr_RC_OK);

    // Step misalignment
    EXPECT_EQ(check_range(data_step_error, 0, &ctl), awemgr_RC_ERR_INVALID_VAL);

    // Range violation
    EXPECT_EQ(check_range(data_range_error, 0, &ctl), awemgr_RC_ERR_INVALID_VAL);
}

/**
```yaml
- id: itest~AWEMGR.FloatParsedRangeCheck~1
  covers: req~AWEMGR.ControlRangeCheckStrictMode~1
  description: |
    Checks float values in strict mode with range information read by the AWC parser
    (VolumeControl gain -90 .. 0, step 0.1): values on the grid, also far from min, are
    accepted, values between two steps, out of range values and NaN are rejected. A max
    not on the grid is accepted.
```
*/
TEST(CheckValueRange, FloatParsedRange)
{
	void *awc = awc_init(TEST_DATA_DIR "/range_awc_file.txt");
	ASSERT_TRUE(awc != NULL);
	awc_ctl_t *ctl_p = awc_get_control_from_awc(awc, "Volume.gain");
	ASSERT_TRUE(ctl_p != NULL);

	const float valid[] = {-0.8f, -0.1f, -45.3f, -89.9f, -90.0f, 0.0f};
	for (unsigned int i = 0; i < sizeof(valid) / sizeof(valid[0]); i++)
		EXPECT_EQ(check_range(valid, i, ctl_p), awemgr_RC_OK) << "value " << valid[i];

	const float invalid[] = {-0.85f, -0.83f, -0.05f, 0.5f, -90.5f, std::nanf("")};
	for (unsigned int i = 0; i < sizeof(invalid) / sizeof(invalid[0]); i++)
		EXPECT_EQ(check_range(invalid, i, ctl_p), awemgr_RC_ERR_INVALID_VAL) << "value " << invalid[i];

	ASSERT_EQ(awc_uninit(&awc), E_AWC_SUCCESS);

	// max not on the grid is accepted, as when quantizing
	awc_ctl_t ctl;
	ctl.fullname = (char*)"OffGrid"; ctl.type = AWC_CTL_FLOAT;
	ctl.range = {0.0, 0.0, 1.0, 0.3};
	const float off_grid[] = {1.0f, 0.95f};
	EXPECT_EQ(check_range(off_grid, 0, &ctl), awemgr_RC_OK);
	EXPECT_EQ(check_range(off_grid, 1, &ctl), awemgr_RC_ERR_INVALID_VAL);
}
