#include "test_fixtures.h"
#include <thread>
#include "Errors.h"

/* ****************************************************************************
 * TEST CASES
 * ***************************************************************************/

/**
```yaml
- id: itest~AWEMGR.SendSpecialCommand_Fail~1
  covers: req~AWEMGR.SendBSPCommand~1
  description: Checks incorrect usage of API is handled correctly.
```
*/
TEST_F(AweMgrTestFixtureSetGetAWCLoaded, SendSpecialCommand_Fail)
{
	int dummy = 0xdead;
	ASSERT_EQ(awemgr_send_command(NULL, 1, 1, &dummy, 4, NULL, 0, NULL), awemgr_RC_ERR);  // no ctx

	ASSERT_EQ(awemgr_send_command(m_ctx, 1, 1, NULL, 1, NULL, 0, NULL), awemgr_RC_ERR);   // no data but sz=1
	ASSERT_EQ(awemgr_send_command(m_ctx, 1, 1, &dummy, 0, NULL, 0, NULL), awemgr_RC_ERR); // data but sz=0

	ASSERT_EQ(awemgr_send_command(m_ctx, 1, 1, &dummy, 4, NULL, 2, NULL), awemgr_RC_ERR); // no respbuf but respsz
	ASSERT_EQ(awemgr_send_command(m_ctx, 1, 1, &dummy, 4, &dummy, 0, NULL), awemgr_RC_ERR); // respbuf but sz=0

	unsigned int buffer_too_large[500];
	ASSERT_EQ(awemgr_send_command(m_ctx, 1, 1, buffer_too_large, 500, NULL, 0, NULL), awemgr_RC_ERR); // req buffer too large
}

/**
```yaml
- id: itest~AWEMGR.CommLockReleaseOnError~1
  covers: req~AWEMGR.SendBSPCommand~1
  description: |
    A send command rejected because its payload does not fit into the tuning buffer releases
    the communication lock: the next call can take the lock right away and reaches the
    (unavailable) backend, reported as awemgr_RC_COMM_FAIL instead of a lock timeout.
```
*/
TEST_F(AweMgrMinimalTestFixture, CommLockReleaseOnError)
{
	struct awemgr_data *mgr_p = NULL;

	// nobody listens on this port, so a call that gets the lock fails with awemgr_RC_COMM_FAIL
	awemgr_config_set(cfg_p, "mgr.comm.socket.ip", "127.0.0.1");
	awemgr_config_set(cfg_p, "mgr.comm.socket.port", "15099");
	awemgr_config_set(cfg_p, "mgr.comm.timeoutms", "200");
	ASSERT_EQ(awemgr_init(&cfg_p, &mgr_p), awemgr_RC_OK);
	ASSERT_EQ(awemgr_load_awc(mgr_p, TEST_DATA_DIR "/designs/minimal/target_files/awc_index.txt", 0), awemgr_RC_OK);
	struct awemgr_ctx *ctx_p = awemgr_get_awc_context(mgr_p, 0);
	ASSERT_TRUE(ctx_p != NULL);

	unsigned int buffer_too_large[500] = { 0 };
	EXPECT_EQ(awemgr_send_command(ctx_p, 1, 0, buffer_too_large, 500, NULL, 0, NULL), awemgr_RC_ERR);

	int dummy = 0xdead;
	EXPECT_EQ(awemgr_send_command(ctx_p, 1, 0, &dummy, 1, NULL, 0, NULL), awemgr_RC_COMM_FAIL);

	ASSERT_EQ(awemgr_exit(&mgr_p), awemgr_RC_OK);
}

/**
```yaml
- id: itest~AWEMGR.SendSpecialCommand_Fail_onAweCore~1
  covers: req~AWEMGR.SendBSPCommand~1
  description: Sends an arbitrary (unknown) command to AWECore and detects that it failed.
```
*/
TEST_F(AweMgrTestFixtureSetGetAWCLoaded, SendSpecialCommand_Fail_onAweCore)
{
	int dummy = 0xdead;
	ASSERT_EQ(awemgr_send_command(m_ctx, 1234, 0, &dummy, 1, NULL, 0, NULL), awemgr_RC_AWECORE_ERROR);
	ASSERT_EQ(awemgr_get_awe_error_code(), E_BADPACKET);
}
