//
// FILE            loraServerTest.c
//
// Copyright 2026 Seamware
// SPDX-License-Identifier: Apache-2.0
//
// The network servers: their uplinks as records, a written fragment as a downlink - over MQTT, with loraTest.c's server
//
#include <stdio.h>                                    // snprintf
#include <string.h>                                   // memset, strlen, strcmp, strstr
#include <time.h>                                     // nanosleep

#include "mocks.h"                                    // *Mock
#include "loraTest.h"                                 // driver*, mqtt*

#define INFO(key, value)  "{\"key\":\"" key "\",\"value\":\"" value "\"}"



static int channelAdd(const char* endpoint, const char* info)
{
  return driver.channelAddInfo(endpoint, BridgeChannelTopic, BridgeDirectionBoth, info);
}

static void uplink(const char* topic, const char* json)
{
  mqttPublish(topic, json, strlen(json));
}

//
// record - an uplink, and the record it is
//
static void record(const char* topic, const char* json, const char* expected)
{
  testBrokerForget();
  uplink(topic, json);
  COR_CHECK(testBrokerAwait("\n", 5000));
  COR_CHECK_STR(testBrokerSaid(), expected);
}

//
// noRecord - an uplink that is none: the one after it is there, alone
//
static void noRecord(const char* topic, const char* json)
{
  testBrokerForget();
  uplink(topic, json);
  uplink("v3/last/devices/d/up", "{\"uplink_message\":{\"decoded_payload\":{\"last\":1}}}");
  COR_CHECK(testBrokerAwait("\"last\":1", 5000));
  COR_CHECK_STR(testBrokerSaid(), "sampleIn iotalora ttn/last {\"last\":1,\"@deviceId\":\"d\",\"@applicationId\":\"last\"} 0\n");
}

static void start(void)
{
  driverStart();
  COR_CHECK_INT(channelAdd("ttn/last", "[" INFO("dataModel", "application_server") "]"), BRIDGE_OK);
  COR_CHECK_STR(mqttNext(5000), "SUBSCRIBE v3/last/devices/+/up");
}



COR_TEST(uplinksOfTheThingsStack)
{
  start();
  COR_CHECK_INT(channelAdd("ttn/farm@ttn", NULL), BRIDGE_OK);
  COR_CHECK_STR(mqttNext(5000), "SUBSCRIBE v3/farm@ttn/devices/+/up");

  record("v3/farm@ttn/devices/node-1/up",
         "{\"end_device_ids\":{\"device_id\":\"node-1\",\"dev_eui\":\"70B3D57ED005A1B2\"},\"received_at\":\"2026-10-20T21:00:01Z\","
          "\"uplink_message\":{\"f_port\":1,\"frm_payload\":\"AWcA1w==\",\"received_at\":\"2026-10-20T21:00:00.250Z\"}}",
         "sampleIn iotalora ttn/farm@ttn {\"temperature_1\":21.5,\"@deviceId\":\"node-1\",\"@applicationId\":\"farm@ttn\",\"@devEui\":\"70B3D57ED005A1B2\",\"@fPort\":1} 1792530000250000000\n");

  record("v3/farm@ttn/devices/node-1/up",             // the message's own time, no f_port, a GPS value: flat
         "{\"received_at\":\"2026-10-20T21:00:01Z\",\"uplink_message\":{\"f_port\":\"1\",\"frm_payload\":\"AYgGdl/ylgoAA+g=\"}}",
         "sampleIn iotalora ttn/farm@ttn {\"gps_1.latitude\":42.3519,\"gps_1.longitude\":-87.9094,\"gps_1.altitude\":10,\"@deviceId\":\"node-1\",\"@applicationId\":\"farm@ttn\"} 1792530001000000000\n");

  noRecord("v3/farm@ttn/devices/node-1/up", "{\"uplink_message\":{\"f_port\":1}}");            // no payload
  noRecord("v3/farm@ttn/devices/node-1/up", "{\"uplink_message\":3}");
  noRecord("v3/farm@ttn/devices/node-1/up", "{\"uplink_message\":{\"frm_payload\":\"AWcA1w=!\"}}");
  noRecord("v3/farm@ttn/devices/node-1/up", "{\"uplink_message\":{\"frm_payload\":\"\"}}");
  noRecord("v3/farm@ttn/devices/node-1/up", "{\"uplink_message\":{\"frm_payload\":\"AWcA\"}}");
  noRecord("v3/farm@ttn/devices/node-1/up", "[]");
  noRecord("v3/farm@ttn/devices/node-1/up", "{\"uplink_message\":");
  noRecord("v3/farm@ttn/devices/node-1/up", "");      // empty
  noRecord("v3/other/devices/node-1/up",         "{\"uplink_message\":{\"frm_payload\":\"AWcA1w==\"}}");   // no DataChannel
  noRecord("v3/farm@ttn/devices/node-1/join",    "{\"uplink_message\":{\"frm_payload\":\"AWcA1w==\"}}");
  noRecord("v3/farm@ttn/devices/node-1",         "{\"uplink_message\":{\"frm_payload\":\"AWcA1w==\"}}");
  noRecord("v3/farm@ttn/devices/node-1/up/a/b/c/d/e", "{\"uplink_message\":{\"frm_payload\":\"AWcA1w==\"}}");
  noRecord("v2/farm@ttn/devices/node-1/up",      "{\"uplink_message\":{\"frm_payload\":\"AWcA1w==\"}}");
  noRecord("v3/farm@ttn/device/node-1/up",       "{\"uplink_message\":{\"frm_payload\":\"AWcA1w==\"}}");
  driver.close();
}



COR_TEST(uplinksOfChirpstack)
{
  start();
  COR_CHECK_INT(channelAdd("cs/app-1", "[" INFO("dataModel", "cbor") "]"), BRIDGE_OK);
  COR_CHECK_STR(mqttNext(5000), "SUBSCRIBE application/app-1/device/+/event/up");
  COR_CHECK_INT(channelAdd("cs/app-1/00aa", "[" INFO("dataModel", "application_server") "]"), BRIDGE_OK);        // the application is subscribed to

  record("application/app-1/device/00bb/event/up",    // {"e": 12.5, "b": h'0102'}
         "{\"time\":\"2026-10-20T23:30:00.000+02:00\",\"deviceInfo\":{\"deviceName\":\"meter a\"},\"fPort\":5,\"data\":\"omFl+UpAYWJCAQI=\"}",
         "sampleIn iotalora cs/app-1 {\"e\":12.5,\"b\":\"AQI=\",\"@deviceId\":\"00bb\",\"@applicationId\":\"app-1\",\"@devEui\":\"00bb\",\"@deviceName\":\"meter a\",\"@fPort\":5} 1792531800000000000\n");
  record("application/app-1/device/00aa/event/up",    // the device's own; v3's deviceName
         "{\"deviceName\":\"m\",\"object\":{\"valve\":{\"open\":true},\"n\":[1]},\"data\":\"!\"}",
         "sampleIn iotalora cs/app-1/00aa {\"valve.open\":true,\"n\":[1],\"@deviceId\":\"00aa\",\"@applicationId\":\"app-1\",\"@devEui\":\"00aa\",\"@deviceName\":\"m\"} 0\n");

  noRecord("application/app-1/device/00aa/event/up",   "{\"data\":\"oWFlAQ==\"}");             // not decoded by the server
  noRecord("application/app-1/device/00aa/event/up",   "{\"object\":3}");
  noRecord("application/app-1/device/00bb/event/up",   "{\"data\":\"AQ==\"}");                 // CBOR, no map
  noRecord("application/app-1/device/00bb/event/up",   "{\"data\":\"oWFl\"}");
  noRecord("application/app-1/device/00bb/event/join", "{\"data\":\"oWFlAQ==\"}");
  noRecord("application/app-1/device/00bb/status/up",  "{\"data\":\"oWFlAQ==\"}");
  noRecord("application/app-1/devices/00bb/event/up",  "{\"data\":\"oWFlAQ==\"}");
  noRecord("app/app-1/device/00bb/event/up",           "{\"data\":\"oWFlAQ==\"}");

  // the application's gone: its device's stays. Then that one: nothing is subscribed to
  COR_CHECK_INT(driver.channelDel("cs/app-1"), BRIDGE_OK);
  noRecord("application/app-1/device/00bb/event/up",   "{\"object\":{\"a\":1}}");
  COR_CHECK_INT(driver.channelDel("cs/app-1/00aa"), BRIDGE_OK);
  COR_CHECK_STR(mqttNext(5000), "UNSUBSCRIBE application/app-1/device/+/event/up");
  driver.close();
}



COR_TEST(anUplinksTime)
{
  struct { const char* time; const char* ns; } v[] =
  {
    { "1970-01-01T00:00:01Z",             "1000000000"          },
    { "2026-10-20T21:00:00.123456789Z",   "1792530000123456789" },
    { "2026-10-20T21:00:00.1234567891Z",  "1792530000123456789" },
    { "2026-10-20T21:00:00-01:30",        "1792535400000000000" },
    { "2261-12-31T23:59:59Z",             "9214646399000000000" },
    { "9999-12-31T23:59:59Z",             "0" },      // past what nanoseconds in 64 bits hold: the broker's clock
    { "1969-12-31T23:59:59Z",             "0" },
    { "2026-13-20T21:00:00Z",             "0" },
    { "2026-10-32T21:00:00Z",             "0" },
    { "2026-10-20T24:00:00Z",             "0" },
    { "2026-10-20T21:60:00Z",             "0" },
    { "2026-10-20T21:00:61Z",             "0" },
    { "2026-10-20T21:00:00",              "0" },
    { "2026-10-20T21:00:00Zulu",          "0" },
    { "2026-10-20T21:00:00+0130",         "0" },
    { "2026-10-20T21:00:00+01:3",         "0" },
    { "2026-10-20T21:00:00+01:60",        "0" },
    { "2026-10-20T21:00:00+24:00",        "0" },
    { "2026-10-20T21:00:00+01:30x",       "0" },
    { "2026-1-20T21:00:00Z",              "0" },
    { "2026-10-20",                       "0" },
    { "now",                              "0" }
  };

  start();
  COR_CHECK_INT(channelAdd("cs/a", "[" INFO("dataModel", "application_server") "]"), BRIDGE_OK);
  COR_CHECK_STR(mqttNext(5000), "SUBSCRIBE application/a/device/+/event/up");

  for (int ix = 0; ix < (int) (sizeof(v) / sizeof(v[0])); ix++)
  {
    char json[256];
    char expected[256];

    snprintf(json, sizeof(json), "{\"time\":\"%s\",\"object\":{\"ix\":%d}}", v[ix].time, ix);
    snprintf(expected, sizeof(expected), "sampleIn iotalora cs/a {\"ix\":%d,\"@deviceId\":\"d\",\"@applicationId\":\"a\",\"@devEui\":\"d\"} %s\n", ix, v[ix].ns);
    record("application/a/device/d/event/up", json, expected);
  }
  driver.close();
}



COR_TEST(whatIsWrittenIsADownlink)
{
  start();
  COR_CHECK_INT(channelAdd("ttn/farm", NULL), BRIDGE_OK);
  COR_CHECK_INT(channelAdd("ttn/dec", "[" INFO("dataModel", "application_server") "," INFO("fPort", "223") "]"), BRIDGE_OK);
  COR_CHECK_INT(channelAdd("cs/a/00aa", "[" INFO("fPort", "2") "]"), BRIDGE_OK);
  COR_CHECK_INT(channelAdd("cs/b", "[" INFO("dataModel", "application_server") "]"), BRIDGE_OK);
  COR_CHECK_INT(channelAdd("cs/c", "[" INFO("dataModel", "cbor") "]"), BRIDGE_OK);
  for (int ix = 0; ix < 5; ix++)
    COR_CHECK(strncmp(mqttNext(5000), "SUBSCRIBE ", 10) == 0);

  COR_CHECK_INT(driver.publish("ttn/farm", "{\"@deviceId\":\"node-1\",\"digital_out_4\":1}"), BRIDGE_OK);
  COR_CHECK_STR(mqttNext(5000), "PUBLISH v3/farm/devices/node-1/down/push {\"downlinks\":[{\"f_port\":1,\"frm_payload\":\"BAEB\",\"priority\":\"NORMAL\"}]}");
  COR_CHECK_INT(driver.publish("ttn/dec", "{\"@deviceId\":\"v\",\"valve.open\":true,\"valve.by.name\":\"x\",\"flow\":2}"), BRIDGE_OK);
  COR_CHECK_STR(mqttNext(5000), "PUBLISH v3/dec/devices/v/down/push {\"downlinks\":[{\"f_port\":223,\"decoded_payload\":{\"valve\":{\"open\":true,\"by\":{\"name\":\"x\"}},\"flow\":2},\"priority\":\"NORMAL\"}]}");
  COR_CHECK_INT(driver.publish("cs/a/00aa", "{\"analog_out_5\":12.5}"), BRIDGE_OK);
  COR_CHECK_STR(mqttNext(5000), "PUBLISH application/a/device/00aa/command/down {\"devEui\":\"00aa\",\"confirmed\":false,\"fPort\":2,\"data\":\"BQME4g==\"}");
  COR_CHECK_INT(driver.publish("cs/b", "{\"@deviceId\":\"00bb\",\"on\":true}"), BRIDGE_OK);
  COR_CHECK_STR(mqttNext(5000), "PUBLISH application/b/device/00bb/command/down {\"devEui\":\"00bb\",\"confirmed\":false,\"fPort\":1,\"object\":{\"on\":true}}");

  COR_CHECK_INT(driver.publish("ttn/none", "{\"digital_out_4\":1}"), BRIDGE_NOT_FOUND);
  COR_CHECK_INT(driver.publish("cs/c", "{\"@deviceId\":\"a\",\"e\":1}"), BRIDGE_UNSUPPORTED);
  COR_CHECK_INT(driver.publish("ttn/farm", "{\"digital_out_4\":1}"), BRIDGE_BAD_INPUT);                          // which device?
  COR_CHECK_INT(driver.publish("ttn/farm", "{\"@deviceId\":\"a\",\"temperature_1\":1}"), BRIDGE_BAD_INPUT);
  COR_CHECK_INT(driver.publish("ttn/farm", "[1]"), BRIDGE_BAD_INPUT);
  COR_CHECK_INT(driver.publish("ttn/farm", "{\"@deviceId\":"), BRIDGE_BAD_INPUT);
  COR_CHECK_INT(driver.publish("ttn/dec", "{\"@deviceId\":\"v\",\"a\":1,\"a.b\":2}"), BRIDGE_BAD_INPUT);        // a, and in it b: both cannot be
  COR_CHECK_INT(driver.publish("ttn/dec", "{\"@deviceId\":\"v\",\"a.b\":2,\"a\":1}"), BRIDGE_BAD_INPUT);
  COR_CHECK_STR(mqttNext(100), "");                   // none of them a downlink
  driver.close();
}



COR_TEST(endpointsAreChecked)
{
  const char* badV[]  = { "", "ttn", "ttn/", "/a", "ttn//d", "ttn/a/", "ttn/a/b/c", "ttn/a/+", "ttn/a/#", "ttn/+", "ttn/a#", "none/a" };
  const char* infoV[] = { INFO("dataModel", "xml"), INFO("fPort", "0"), INFO("fPort", "224"), INFO("fPort", "x"), INFO("fPort", "2x"), INFO("fPort", ""), INFO("fPort", "4294967298") };
  char        name[600];
  char        info[128];

  driverStart();

  for (int ix = 0; ix < (int) (sizeof(badV) / sizeof(badV[0])); ix++)
    COR_CHECK_INT(channelAdd(badV[ix], NULL), BRIDGE_BAD_INPUT);

  for (int ix = 0; ix < (int) (sizeof(infoV) / sizeof(infoV[0])); ix++)
  {
    snprintf(info, sizeof(info), "[%s]", infoV[ix]);
    COR_CHECK_INT(channelAdd("ttn/a", info), BRIDGE_BAD_INPUT);
    COR_CHECK_INT(driver.channelDel("ttn/a"), BRIDGE_NOT_FOUND);
  }

  //
  // An application or a device of 255 characters, not of 256; and no endpoint is cut
  //
  memset(name, 'n', sizeof(name));
  memcpy(name, "ttn/", 4);
  name[4 + 256] = 0;
  COR_CHECK_INT(channelAdd(name, NULL), BRIDGE_BAD_INPUT);
  name[4 + 255] = 0;
  COR_CHECK_INT(channelAdd(name, NULL), BRIDGE_OK);
  COR_CHECK_INT(strlen(mqttNext(5000)), 10 + 3 + 255 + 13);
  COR_CHECK_INT(driver.channelDel(name), BRIDGE_OK);
  COR_CHECK_INT(strlen(mqttNext(5000)), 12 + 3 + 255 + 13);
  memset(name, 'n', sizeof(name));
  memcpy(name, "ttn/a/", 6);
  name[6 + 256] = 0;
  COR_CHECK_INT(channelAdd(name, NULL), BRIDGE_BAD_INPUT);
  name[6 + 256] = 'n';
  name[599]     = 0;
  COR_CHECK_INT(channelAdd(name, NULL), BRIDGE_BAD_INPUT);
  driver.close();
}



//
// opens - whether one server, with these members, opens
//
static bool opens(const char* name, const char* members)
{
  char config[1024];

  snprintf(config, sizeof(config), "{ \"iotalora\": { \"servers\": { \"%s\": { %s } } } }", name, members);

  int r = driverInit(config);

  driver.close();
  return (r == BRIDGE_OK);
}

static char askedHost[300];
static int  askedPort;

static int connectAsked(struct mosquitto* m, const char* host, int port, int keepalive)
{
  (void) m;
  (void) keepalive;
  snprintf(askedHost, sizeof(askedHost), "%s", host);
  askedPort = port;
  return MOSQ_ERR_ERRNO;                              // not up yet
}

static int connectRefused(struct mosquitto* m, const char* host, int port, int keepalive)
{
  connectAsked(m, host, port, keepalive);
  return MOSQ_ERR_INVAL;
}

static int noLoop(struct mosquitto* m)
{
  (void) m;
  return MOSQ_ERR_ERRNO;
}

static struct mosquitto* noMosquitto(const char* id, bool clean, void* obj)
{
  (void) id;
  (void) clean;
  (void) obj;
  return NULL;
}

static void* noCalloc(size_t n, size_t size)
{
  (void) n;
  (void) size;
  return NULL;
}

static int noPassword(struct mosquitto* m, const char* username, const char* password)
{
  (void) m;
  (void) username;
  (void) password;
  return MOSQ_ERR_NOMEM;
}

static char tlsCa[256];

static int tlsAsked(struct mosquitto* m, const char* cafile, const char* capath, const char* certfile, const char* keyfile, int (*pw)(char*, int, int, void*))
{
  (void) m;
  (void) certfile;
  (void) keyfile;
  (void) pw;
  snprintf(tlsCa, sizeof(tlsCa), "%s %s", (cafile != NULL) ? cafile : "-", (capath != NULL) ? capath : "-");
  return MOSQ_ERR_SUCCESS;
}

COR_TEST(aServersConfiguration)
{
  const char* badV[] =
  {
    "\"uri\": \"mqtt://h\"", "\"kind\": \"loriot\", \"uri\": \"mqtt://h\"", "\"kind\": 1, \"uri\": \"mqtt://h\"",
    "\"kind\": \"ttn\"", "\"kind\": \"ttn\", \"uri\": \"h:1883\"", "\"kind\": \"ttn\", \"uri\": \"http://h\"", "\"kind\": \"ttn\", \"uri\": \"mqtt://\"",
    "\"kind\": \"ttn\", \"uri\": \"mqtt://:1883\"", "\"kind\": \"ttn\", \"uri\": \"mqtt://h:0\"", "\"kind\": \"ttn\", \"uri\": \"mqtt://h:65536\"",
    "\"kind\": \"ttn\", \"uri\": \"mqtt://h:18x83\"", "\"kind\": \"ttn\", \"uri\": \"mqtt://h:\"", "\"kind\": \"ttn\", \"uri\": \"mqtts://h\", \"caFile\": \"/no/such/file\""
  };

  mosquitto_connect_asyncMock = connectAsked;

  for (int ix = 0; ix < (int) (sizeof(badV) / sizeof(badV[0])); ix++)
    COR_CHECK(opens("s", badV[ix]) == false);
  COR_CHECK(opens("", "\"kind\": \"ttn\", \"uri\": \"mqtt://h\"") == false);                   // no endpoint could name it
  COR_CHECK(opens("a/b", "\"kind\": \"ttn\", \"uri\": \"mqtt://h\"") == false);
  COR_CHECK(opens("0123456789012345678901234567890123456789012345678901234567890123", "\"kind\": \"ttn\", \"uri\": \"mqtt://h\"") == false);

  struct { const char* uri; const char* host; int port; } v[] =
  {
    { "mqtt://h",          "h",         1883  },
    { "mqtt://10.0.0.1:1", "10.0.0.1",  1     },
    { "mqtt://h:65535/",   "h",         65535 },
    { "mqtt://h/a:5",      "h",         1883  },
    { "mqtts://h",         "h",         8883  },
    { "mqtts://h:8884",    "h",         8884  }
  };

  mosquitto_tls_setMock = tlsAsked;
  for (int ix = 0; ix < (int) (sizeof(v) / sizeof(v[0])); ix++)
  {
    char members[128];

    snprintf(members, sizeof(members), "\"kind\": \"ttn\", \"uri\": \"%s\"", v[ix].uri);
    COR_CHECK(opens("s", members));
    COR_CHECK_STR(askedHost, v[ix].host);
    COR_CHECK_INT(askedPort, v[ix].port);
  }
  COR_CHECK_STR(tlsCa, "- /etc/ssl/certs");
  COR_CHECK(opens("s", "\"kind\": \"ttn\", \"uri\": \"mqtts://h\", \"caFile\": \"/my/ca.crt\""));
  COR_CHECK_STR(tlsCa, "/my/ca.crt -");

  char members[400];                                  // a host of 256
  snprintf(members, sizeof(members), "\"kind\": \"ttn\", \"uri\": \"mqtt://%0256d\"", 1);
  COR_CHECK(opens("s", members) == false);

  //
  // The system's failures
  //
  const char* good = "\"kind\": \"ttn\", \"uri\": \"mqtt://h\"";

  mosquitto_connect_asyncMock = connectRefused;
  COR_CHECK(opens("s", good) == false);
  mosquitto_connect_asyncMock = connectAsked;
  mosquitto_loop_startMock    = noLoop;
  COR_CHECK(opens("s", good) == false);
  mosquitto_loop_startMock    = NULL;
  mosquitto_newMock           = noMosquitto;
  COR_CHECK(opens("s", good) == false);
  mosquitto_newMock           = NULL;
  callocMock                  = noCalloc;
  COR_CHECK(opens("s", good) == false);
  callocMock                  = NULL;
}



COR_TEST(credentials)
{
  const char* config = "{ \"iotalora\": { \"servers\": { \"ttn\": { \"kind\": \"ttn\", \"uri\": \"mqtt://127.0.0.1:%%d\", \"username\": \"farm@ttn\", %s } } } }";
  char        text[512];

  mqttOpen(0);
  snprintf(text, sizeof(text), config, "\"password\": \"NNSXS.1\"");
  COR_CHECK_INT(driverInit(text), BRIDGE_OK);
  COR_CHECK_STR(mqttNext(5000), "CONNECT farm@ttn NNSXS.1");
  driver.close();

  setenv("LORA_TEST_KEY", "NNSXS.2", 1);
  snprintf(text, sizeof(text), config, "\"passwordEnv\": \"LORA_TEST_KEY\"");
  COR_CHECK_INT(driverInit(text), BRIDGE_OK);
  COR_CHECK_STR(mqttNext(5000), "CONNECT farm@ttn NNSXS.2");
  driver.close();

  mosquitto_username_pw_setMock = noPassword;         // the server is to refuse it, then
  COR_CHECK_INT(driverInit(text), BRIDGE_OK);
  COR_CHECK_STR(mqttNext(5000), "CONNECT");
  driver.close();
}



//
// Refused, lost: it connects again by itself, and subscribes to what there is then
//
COR_TEST(aServerThatComesAndGoes)
{
  mqttOpen(5);                                        // not authorized
  COR_CHECK_INT(driverInit("{ \"iotalora\": { \"servers\": { \"ttn\": { \"kind\": \"ttn\", \"uri\": \"mqtt://127.0.0.1:%d\" } } } }"), BRIDGE_OK);
  COR_CHECK_STR(mqttNext(5000), "CONNECT");

  COR_CHECK_INT(channelAdd("ttn/a", NULL), BRIDGE_OK);
  COR_CHECK_INT(channelAdd("ttn/a/d", NULL), BRIDGE_OK);
  COR_CHECK_INT(channelAdd("ttn/b", NULL), BRIDGE_OK);
  COR_CHECK_INT(driver.publish("ttn/a", "{\"@deviceId\":\"d\",\"digital_out_1\":1}"), BRIDGE_ERR);               // not connected

  mqttRefuse(0);
  mqttDrop();
  const char* s;
  while (strcmp(s = mqttNext(10000), "CONNECT") == 0)
    ;
  COR_CHECK_STR(s, "SUBSCRIBE v3/b/devices/+/up");    // the last first, an application once
  COR_CHECK_STR(mqttNext(5000), "SUBSCRIBE v3/a/devices/+/up");

  COR_CHECK_INT(driver.channelDel("ttn/b"), BRIDGE_OK);
  COR_CHECK_STR(mqttNext(5000), "UNSUBSCRIBE v3/b/devices/+/up");
  mqttDrop();
  COR_CHECK_STR(mqttNext(10000), "CONNECT");
  COR_CHECK_STR(mqttNext(5000), "SUBSCRIBE v3/a/devices/+/up");
  COR_CHECK_STR(mqttNext(100), "");
  driver.close();
}



//
// close, while the server's thread is in the middle of its subscriptions: it is waited for. It was cancelled there, its mutex locked,
// and close never returned
//
static volatile bool subscribing = false;

static int slowSubscribe(struct mosquitto* m, int* mid, const char* sub, int qos)
{
  struct timespec ts = { 0, 300 * 1000000 };

  subscribing = true;
  nanosleep(&ts, NULL);                               // where a thread can be cancelled
  return __real_mosquitto_subscribe(m, mid, sub, qos);
}

COR_TEST(closedWhileItSubscribes)
{
  mqttOpen(5);
  COR_CHECK_INT(driverInit("{ \"iotalora\": { \"servers\": { \"ttn\": { \"kind\": \"ttn\", \"uri\": \"mqtt://127.0.0.1:%d\" } } } }"), BRIDGE_OK);
  COR_CHECK_INT(channelAdd("ttn/a", NULL), BRIDGE_OK);
  mosquitto_subscribeMock = slowSubscribe;
  mqttRefuse(0);
  mqttDrop();
  for (int ms = 0; (subscribing == false) && (ms < 10000); ms++)
  {
    struct timespec ts = { 0, 1000000 };
    nanosleep(&ts, NULL);
  }
  COR_CHECK(subscribing);
  driver.close();
}



// -----------------------------------------------------------------------------
//
// Out of memory: the nth allocation from now on - in the thread that says so, or in the others
//
static volatile int  failAt = 0;
static volatile bool failed = false;
static __thread bool here   = false;
static volatile bool inHere = false;

static bool fails(void)
{
  if ((failAt == 0) || (here != inHere) || (--failAt > 0))
    return false;
  failed = true;
  return true;
}

static void*    callocFails(size_t n, size_t size)                       { return fails() ? NULL : __real_calloc(n, size);            }
static void*    mallocFails(size_t size)                                 { return fails() ? NULL : __real_malloc(size);               }
static char*    strdupFails(const char* s)                               { return fails() ? NULL : __real_strdup(s);                  }
static char*    allocFails(CorAlloc* kaP, unsigned long long size)       { return fails() ? NULL : __real_corAlloc(kaP, size);        }
static CorNode* objectFails(CorAlloc* kaP, const char* name)             { return fails() ? NULL : __real_corTreeObject(kaP, name);   }
static CorNode* cloneFails(CorAlloc* kaP, CorNode* nodeP)                { return fails() ? NULL : __real_corTreeClone(kaP, nodeP);   }

static void* noMallocThere(size_t size)               // not in the other threads, any
{
  if (here)
    return __real_malloc(size);
  failed = true;
  return NULL;
}

static void failTheNth(int n, bool inThisThread)
{
  here   = true;
  inHere = inThisThread;
  failed = false;
  failAt = n;
}

COR_TEST(noMemoryForAnEndpoint)
{
  driverStart();
  callocMock = callocFails;
  strdupMock = strdupFails;

  int n;
  for (n = 1; ; n++)                                  // the info's two copies, the endpoint, its three strings
  {
    failTheNth(n, true);
    int r = channelAdd("ttn/a/d", "[" INFO("dataModel", "cbor") "]");
    failAt = 0;
    if (failed == false)
    {
      COR_CHECK_INT(r, BRIDGE_OK);
      break;
    }
    COR_CHECK_INT(r, BRIDGE_ERR);
    COR_CHECK_INT(driver.channelDel("ttn/a/d"), BRIDGE_NOT_FOUND);
  }
  COR_CHECK_INT(n, 7);
  driver.close();
}

COR_TEST(noMemoryForAnUplink)
{
  mqttOpen(0);                                        // one server: the uplinks are taken in one thread
  COR_CHECK_INT(driverInit("{ \"iotalora\": { \"servers\": { \"ttn\": { \"kind\": \"ttn\", \"uri\": \"mqtt://127.0.0.1:%d\" } } } }"), BRIDGE_OK);
  COR_CHECK_STR(mqttNext(5000), "CONNECT");
  COR_CHECK_INT(channelAdd("ttn/last", "[" INFO("dataModel", "application_server") "]"), BRIDGE_OK);
  COR_CHECK_STR(mqttNext(5000), "SUBSCRIBE v3/last/devices/+/up");
  COR_CHECK_INT(channelAdd("ttn/a", NULL), BRIDGE_OK);
  COR_CHECK_STR(mqttNext(5000), "SUBSCRIBE v3/a/devices/+/up");

  //
  // The message's copy; an object (the message's, the LPP values', the record's); a value's copy; the record's text. Whichever
  // fails: no record, and the next uplink is one
  //
  for (int step = 0; step < 4; step++)
  {
    corAllocMock      = (step == 0) ? allocFails  : NULL;
    corTreeObjectMock = (step == 1) ? objectFails : NULL;
    corTreeCloneMock  = (step == 2) ? cloneFails  : NULL;
    mallocMock        = (step == 3) ? noMallocThere : NULL;

    for (int n = 1; ; n++)
    {
      testBrokerForget();
      failTheNth(n, false);
      uplink("v3/a/devices/node-1/up", "{\"uplink_message\":{\"frm_payload\":\"AWcA1w==\"}}");
      while ((failed == false) && (testBrokerSaid()[0] == 0))
      {
        struct timespec ts = { 0, 1000000 };
        nanosleep(&ts, NULL);
      }
      failAt = 0;
      if (failed == false)
      {
        COR_CHECK(n > 1);
        break;
      }
      if (step == 3)
        nanosleep(&(struct timespec) { 0, 100 * 1000000 }, NULL);        // any malloc of the uplink's, not the first alone
      mallocMock = NULL;
      noRecord("v3/none/devices/d/up", "{}");
      if ((step == 0) || (step == 3))
        break;                                        // the first corAlloc: the others are the parser's and the tree's own
    }
  }
  driver.close();
}

static int noPublish(struct mosquitto* m, int* mid, const char* topic, int len, const void* payload, int qos, bool retain)
{
  (void) m;
  (void) mid;
  (void) topic;
  (void) len;
  (void) payload;
  (void) qos;
  (void) retain;
  return MOSQ_ERR_NOMEM;
}

COR_TEST(noMemoryForADownlink)
{
  start();
  COR_CHECK_INT(channelAdd("ttn/lpp", NULL), BRIDGE_OK);
  COR_CHECK_INT(channelAdd("ttn/dec", "[" INFO("dataModel", "application_server") "]"), BRIDGE_OK);
  COR_CHECK(mqttNext(5000)[0] == 'S');
  COR_CHECK(mqttNext(5000)[0] == 'S');

  mosquitto_publishMock = noPublish;
  COR_CHECK_INT(driver.publish("ttn/lpp", "{\"@deviceId\":\"d\",\"digital_out_1\":1}"), BRIDGE_ERR);
  mosquitto_publishMock = NULL;

  struct { const char* endpoint; const char* json; int n; int alloc; int object; int clone; int text; } v[] =
  {
    { "ttn/lpp", "{\"@deviceId\":\"d\",\"digital_out_1\":1}", 1, 1, 0, 0, 0 },                 // the fragment's copy
    { "ttn/lpp", "{\"@deviceId\":\"d\",\"digital_out_1\":1}", 1, 0, 0, 0, 1 },                 // the message's text
    { "ttn/dec", "{\"@deviceId\":\"d\",\"a.b\":1}",           1, 0, 1, 0, 0 },                 // the payload, a in it
    { "ttn/dec", "{\"@deviceId\":\"d\",\"a.b\":1}",           2, 0, 1, 0, 0 },
    { "ttn/dec", "{\"@deviceId\":\"d\",\"a.b\":1}",           1, 0, 0, 1, 0 }                  // b
  };

  for (int ix = 0; ix < (int) (sizeof(v) / sizeof(v[0])); ix++)
  {
    failTheNth(v[ix].n, true);
    corAllocMock      = v[ix].alloc  ? allocFails  : NULL;
    corTreeObjectMock = v[ix].object ? objectFails : NULL;
    corTreeCloneMock  = v[ix].clone  ? cloneFails  : NULL;
    mallocMock        = v[ix].text   ? mallocFails : NULL;
    COR_CHECK_INT(driver.publish(v[ix].endpoint, v[ix].json), BRIDGE_ERR);
    COR_CHECK(failed);
  }

  //
  // Any of corAlloc's: never a downlink that is not whole, never said to be sent
  //
  corTreeCloneMock = NULL;
  corAllocMock     = allocFails;
  int errs = 0;
  for (int n = 1; ; n++)
  {
    failTheNth(n, true);
    int r = driver.publish("ttn/dec", "{\"@deviceId\":\"d\",\"a\":1}");
    failAt = 0;
    if (failed == false)
      break;
    if (n > 20)
      break;
    COR_CHECK((r == BRIDGE_ERR) || (r == BRIDGE_BAD_INPUT));
    errs += (r == BRIDGE_ERR);
  }
  COR_CHECK(errs >= 2);                               // the fragment's copy, the column's name
  driver.close();
}
