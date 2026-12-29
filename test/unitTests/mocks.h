#ifndef TEST_MOCKS_H_
#define TEST_MOCKS_H_

//
// FILE            mocks.h
//
// Copyright 2026 Seamware
// SPDX-License-Identifier: Apache-2.0
//
// The functions that a unit test can replace (corBase corUnitTest.h, COR_MOCK) - one line each, the makefile reads them
//
#include <stdbool.h>                                  // bool
#include <stdio.h>                                    // FILE
#include <stdlib.h>                                   // size_t

#include <mosquitto.h>                                // mosquitto_*

#include "corAlloc/CorAlloc.h"                        // CorAlloc
#include "corBase/corUnitTest.h"                      // COR_MOCK
#include "corTree/CorNode.h"                          // CorNode
#include "corTree/corTreeClone.h"                     // corTreeClone

COR_MOCK(void*, malloc, (size_t size), (size))
COR_MOCK(void*, calloc, (size_t n, size_t size), (n, size))
COR_MOCK(char*, strdup, (const char* s), (s))
COR_MOCK(size_t, fread, (void* buf, size_t size, size_t n, FILE* fP), (buf, size, n, fP))
COR_MOCK(char*, corAlloc, (CorAlloc* kaP, unsigned long long size), (kaP, size))
COR_MOCK(CorNode*, corTreeObject, (CorAlloc* kaP, const char* name), (kaP, name))
COR_MOCK(CorNode*, corTreeArray, (CorAlloc* kaP, const char* name), (kaP, name))
COR_MOCK(CorNode*, corTreeInteger, (CorAlloc* kaP, const char* name, long long value), (kaP, name, value))
COR_MOCK(CorNode*, corTreeClone, (CorAlloc* kaP, CorNode* nodeP), (kaP, nodeP))
COR_MOCK(struct mosquitto*, mosquitto_new, (const char* id, bool clean, void* obj), (id, clean, obj))
COR_MOCK(int, mosquitto_username_pw_set, (struct mosquitto* mosq, const char* username, const char* password), (mosq, username, password))
COR_MOCK(int, mosquitto_loop_start, (struct mosquitto* mosq), (mosq))
COR_MOCK(int, mosquitto_subscribe, (struct mosquitto* mosq, int* mid, const char* sub, int qos), (mosq, mid, sub, qos))
COR_MOCK(int, mosquitto_publish, (struct mosquitto* mosq, int* mid, const char* topic, int len, const void* payload, int qos, bool retain),
         (mosq, mid, topic, len, payload, qos, retain))
COR_MOCK(int, mosquitto_connect_async, (struct mosquitto* mosq, const char* host, int port, int keepalive), (mosq, host, port, keepalive))
COR_MOCK(int, mosquitto_tls_set, (struct mosquitto* mosq, const char* cafile, const char* capath, const char* certfile, const char* keyfile,
                                  int (*pw)(char* buf, int size, int rwflag, void* userdata)), (mosq, cafile, capath, certfile, keyfile, pw))

#endif  // TEST_MOCKS_H_
