#ifndef TEST_LORATEST_H_
#define TEST_LORATEST_H_

//
// FILE            loraTest.h
//
// Copyright 2026 Seamware
// SPDX-License-Identifier: Apache-2.0
//
// What the unit tests share: the plugin registered and started as the broker does it, and an MQTT server for it to talk to - as
// much of MQTT 3.1.1 as a network server's integration is
//
#include "corBase/corUnitTest.h"                      // COR_TEST, COR_CHECK*
#include "corBridge/BridgeDriver.h"                   // BridgeDriver
#include "corBridge/bridgeTestBroker.h"               // testBroker, testBrokerSaid, testBrokerAwait

extern BridgeDriver  driver;                          // the plugin's, once driverInit is called

extern int           driverInit(const char* config);  // bridgeRegister, and init with a file that holds config - NULL: no file; a %d: mqttPort

//
// The MQTT server. mqttAwait waits for what the plugin sent, a line each, in order - and has read it:
//
//   CONNECT [<username> <password>] | SUBSCRIBE <topic> | UNSUBSCRIBE <topic> | PUBLISH <topic> <payload>
//
extern int           mqttPort;                        // 0: none open

extern void          mqttOpen(int connack);           // the server; connack: how it answers a CONNECT (0: accepted)
extern const char*   mqttNext(int ms);                // the next line; "" after ms
extern void          mqttPublish(const char* topic, const void* payload, int len);     // QoS 0
extern void          mqttDrop(void);                  // the connection closed
extern void          mqttRefuse(int connack);         // from now on

//
// driverStart - two servers' configuration, "ttn" and "cs", the server open, both connected
//
extern void          driverStart(void);

#endif  // TEST_LORATEST_H_
