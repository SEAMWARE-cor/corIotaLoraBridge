//
// FILE            loraRegisterTest.c
//
// Copyright 2026 Seamware
// SPDX-License-Identifier: Apache-2.0
//
// The seam: the plugin registered, configured, given channels and stopped as the broker does it
//
#include <stdio.h>                                    // FILE
#include <string.h>                                   // strncmp

#include "mocks.h"                                    // freadMock, mallocMock
#include "loraTest.h"                                 // driver, driverInit, driverStart

extern void bridgeRegister(BridgeDriver* driverP);



COR_TEST(registerFillsWhatTheBrokerHas)
{
  struct { int abi; bool info; bool typed; } v[] =
  {
    { 0,                  false, false },             // from before the handshake
    { 8,                  false, false },
    { 9,                  true,  false },
    { 15,                 true,  true  },
    { BRIDGE_ABI_VERSION, true,  true  }
  };

  for (int ix = 0; ix < (int) (sizeof(v) / sizeof(v[0])); ix++)
  {
    BridgeDriver d = { .abiVersion = v[ix].abi };

    bridgeRegister(&d);
    COR_CHECK_STR(d.alias, "iotalora");
    COR_CHECK_INT(d.abiVersion, BRIDGE_ABI_VERSION);
    COR_CHECK((d.init != NULL) && (d.close != NULL) && (d.channelAdd != NULL) && (d.channelDel != NULL) && (d.publish != NULL));
    COR_CHECK((d.channelAddInfo  != NULL) == v[ix].info);
    COR_CHECK((d.channelTypedAdd != NULL) == v[ix].typed);
    COR_CHECK(strncmp(d.versionInfo(), "iotalora 0.1.0 (libmosquitto ", 29) == 0);
  }
}



static size_t halfRead(void* buf, size_t size, size_t n, FILE* fP)
{
  (void) buf;
  (void) size;
  (void) fP;
  return n / 2;
}

static void* noMemory(size_t size)
{
  (void) size;
  return NULL;
}

COR_TEST(noServersNoPlugin)
{
  const char* v[] = { NULL, "{}", "not JSON", "{ \"iotalora\": {} }", "{ \"iotalora\": 1 }", "{ \"iotalora\": { \"servers\": {} } }",
                      "{ \"iotalora\": { \"servers\": [ 1 ] } }", "{ \"iotalora\": { \"servers\": { \"ttn\": \"mqtt://localhost\" } } }" };

  for (int ix = 0; ix < (int) (sizeof(v) / sizeof(v[0])); ix++)
  {
    COR_CHECK_INT(driverInit(v[ix]), BRIDGE_ERR);
    driver.close();
  }

  const char* good = "{ \"iotalora\": { \"servers\": { \"ttn\": { \"kind\": \"ttn\", \"uri\": \"mqtt://127.0.0.1:1\" } } } }";

  COR_CHECK_INT(driverInit(good), BRIDGE_OK);         // it is not there yet: it is waited for
  driver.close();
  freadMock = halfRead;
  COR_CHECK_INT(driverInit(good), BRIDGE_ERR);
  freadMock  = NULL;
  mallocMock = noMemory;
  COR_CHECK_INT(driverInit(good), BRIDGE_ERR);
  mallocMock = NULL;

  driver = (BridgeDriver) { .abiVersion = BRIDGE_ABI_VERSION };
  bridgeRegister(&driver);
  COR_CHECK_INT(driver.init("/no/such/file", &testBroker), BRIDGE_ERR);
}



COR_TEST(dataChannelsOnly)
{
  driverStart();

  COR_CHECK_INT(driver.channelTypedAdd("ttn/a", BridgeChannelTypeDataChannel, BridgeChannelTopic, BridgeDirectionIn, NULL), BRIDGE_OK);
  COR_CHECK_INT(driver.channelTypedAdd("ttn/b", BridgeChannelTypeAssetChannel, BridgeChannelTopic, BridgeDirectionIn, NULL), BRIDGE_UNSUPPORTED);
  COR_CHECK_STR(testBrokerSaid(), "channelStatusIn iotalora ttn/b 1 the iotalora bridge carries DataChannels only - an uplink is a record\n");

  testBrokerForget();
  testBroker.abiVersion = 11;                         // a broker with no channelStatusIn: the log has the reason
  COR_CHECK_INT(driver.channelTypedAdd("ttn/b", BridgeChannelTypeAssetChannel, BridgeChannelTopic, BridgeDirectionIn, NULL), BRIDGE_UNSUPPORTED);
  COR_CHECK_STR(testBrokerSaid(), "");

  COR_CHECK_INT(driver.channelAdd("cs/c", BridgeChannelTopic, BridgeDirectionIn), BRIDGE_OK);
  COR_CHECK_INT(driver.channelAddInfo("cs", BridgeChannelTopic, BridgeDirectionIn, NULL), BRIDGE_BAD_INPUT);
  COR_CHECK_INT(driver.channelDel("cs/c"), BRIDGE_OK);
  COR_CHECK_INT(driver.channelDel("cs/c"), BRIDGE_NOT_FOUND);
  driver.close();
}
