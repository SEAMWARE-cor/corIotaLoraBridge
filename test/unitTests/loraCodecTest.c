//
// FILE            loraCodecTest.c
//
// Copyright 2026 Seamware
// SPDX-License-Identifier: Apache-2.0
//
// A frame's payload as values and values as a frame: the examples of the Cayenne LPP documentation, of RFC 8949 (CBOR, appendix A)
// and of RFC 4648 (base64, chapter 10) - and what is cut short, too long or not one at all
//
#include <stdio.h>                                    // snprintf
#include <stdlib.h>                                   // rand_r, realloc
#include <string.h>                                   // memcpy, memcmp, strlen, strcmp

#include "corAlloc/corAllocBufferInit.h"              // corAllocBufferInit
#include "corAlloc/corAllocBufferReset.h"             // corAllocBufferReset
#include "corJson/CorJson.h"                          // CorJson
#include "corJson/corJsonCreate.h"                    // corJsonCreate
#include "corJson/corJsonParse.h"                     // corJsonParse
#include "corJson/corJsonRender.h"                    // corJsonFastRender
#include "corTree/corTreeBuilder.h"                   // corTreeObject

#include "../../src/loraCodec.h"                      // lora*
#include "mocks.h"                                    // corAllocMock, corTree*Mock
#include "loraTest.h"                                 // COR_TEST, COR_CHECK*

typedef enum Codec { Lpp, Cbor } Codec;



//
// bytesDecoded - a frame decoded, as JSON; or why not. The frame's memory is of just its size: a read past it is seen by the sanitizers
//
static const char* bytesDecoded(Codec codec, const void* bytes, int len)
{
  static char    json[64 * 1024];
  static char    buf[8 * 1024];
  unsigned char* exact = malloc((len > 0) ? len : 1);
  const char*    why   = NULL;
  CorNode*       nodeP;
  CorAlloc       ka;

  memcpy(exact, bytes, len);
  corAllocBufferInit(&ka, buf, sizeof(buf), 16 * 1024, NULL, "test");

  if (codec == Lpp)
  {
    nodeP = corTreeObject(&ka, NULL);
    why   = loraLppDecode(&ka, exact, len, nodeP);
  }
  else
  {
    nodeP = loraCborDecode(&ka, exact, len, &why);
    COR_CHECK((nodeP == NULL) == (why != NULL));
  }

  if (why == NULL)
    corJsonFastRender(nodeP, json);
  corAllocBufferReset(&ka, false);
  free(exact);
  return (why != NULL) ? why : json;
}

static const char* decoded(Codec codec, const char* hex)
{
  unsigned char bytes[1024];
  int           len = 0;
  int           n;

  for (unsigned int b; sscanf(hex, "%2x%n", &b, &n) == 1; hex += n)
    bytes[len++] = b;
  return bytesDecoded(codec, bytes, len);
}



COR_TEST(theCayenneDocumentationsExamples)
{
  COR_CHECK_STR(decoded(Lpp, "0367011005 6700ff"),      "{\"temperature_3\":27.2,\"temperature_5\":25.5}");
  COR_CHECK_STR(decoded(Lpp, "0167ffd7067104d2fb2e0000"), "{\"temperature_1\":-4.1,\"accelerometer_6\":{\"x\":1.234,\"y\":-1.234,\"z\":0}}");
  COR_CHECK_STR(decoded(Lpp, "018806765ff2960a0003e8"), "{\"gps_1\":{\"latitude\":42.3519,\"longitude\":-87.9094,\"altitude\":10}}");
}



COR_TEST(everyLppType)
{
  COR_CHECK_STR(decoded(Lpp, "0100ff"),             "{\"digital_in_1\":255}");
  COR_CHECK_STR(decoded(Lpp, "ff0100"),             "{\"digital_out_255\":0}");
  COR_CHECK_STR(decoded(Lpp, "00028000"),           "{\"analog_in_0\":-327.68}");
  COR_CHECK_STR(decoded(Lpp, "00037fff"),           "{\"analog_out_0\":327.67}");
  COR_CHECK_STR(decoded(Lpp, "0265ffff"),           "{\"luminosity_2\":65535}");               // unsigned
  COR_CHECK_STR(decoded(Lpp, "026601"),             "{\"presence_2\":1}");
  COR_CHECK_STR(decoded(Lpp, "0268c9"),             "{\"relative_humidity_2\":100.5}");
  COR_CHECK_STR(decoded(Lpp, "02732794"),           "{\"barometric_pressure_2\":1013.2}");
  COR_CHECK_STR(decoded(Lpp, "02738000"),           "{\"barometric_pressure_2\":3276.8}");     // unsigned
  COR_CHECK_STR(decoded(Lpp, "0386ff9c00648000"),   "{\"gyrometer_3\":{\"x\":-1,\"y\":1,\"z\":-327.68}}");
  COR_CHECK_STR(decoded(Lpp, "0388800000 7fffffffffff"), "{\"gps_3\":{\"latitude\":-838.8608,\"longitude\":838.8607,\"altitude\":-0.01}}");
}



COR_TEST(lppFramesThatAreNone)
{
  const char* longFrame = "0167ffd7 067104d2fb2e0000 018806765ff2960a0003e8 026601";
  const char* inValue   = "a Cayenne LPP frame ends inside a value";
  const char* inHeader  = "a Cayenne LPP frame ends inside a value's channel and type";
  const char* tooShort  = "a Cayenne LPP frame has 3 bytes at least";

  COR_CHECK_STR(decoded(Lpp, ""),           tooShort);
  COR_CHECK_STR(decoded(Lpp, "0100"),       tooShort);
  COR_CHECK_STR(decoded(Lpp, "010001 02"),  inHeader);
  COR_CHECK_STR(decoded(Lpp, "010001 0200"), inValue);
  COR_CHECK_STR(decoded(Lpp, "0109c800"),   "a Cayenne LPP data type that is not known - the rest of the frame cannot be read");

  //
  // A frame cut anywhere but between two values
  //
  unsigned char bytes[64];
  int           len = 0;
  int           n;
  for (unsigned int b; sscanf(longFrame, "%2x%n", &b, &n) == 1; longFrame += n)
    bytes[len++] = b;
  COR_CHECK_INT(len, 26);
  for (int cut = 0; cut <= len; cut++)
  {
    const char* s = bytesDecoded(Lpp, bytes, cut);
    COR_CHECK((s[0] == '{') == ((cut == 4) || (cut == 12) || (cut == 23) || (cut == 26)));
  }

  unsigned int seed = 7;                              // and noise, of types that are known
  for (int round = 0; round < 50000; round++)
  {
    static const unsigned char typeV[] = { 0, 1, 2, 3, 101, 102, 103, 104, 113, 115, 134, 136, 9 };
    unsigned char              noise[40];
    int                        size = rand_r(&seed) % (sizeof(noise) + 1);

    for (int ix = 0; ix < size; ix++)
      noise[ix] = (rand_r(&seed) % 2) ? typeV[rand_r(&seed) % 13] : rand_r(&seed);
    const char* s = bytesDecoded(Lpp, noise, size);
    COR_CHECK((s[0] == '{') || (s[0] == 'a'));
  }
}



//
// encoded - what a fragment writes, as hex; or why not
//
static const char* encoded(const char* fragment, int size)
{
  static char   hex[512];
  unsigned char bytes[242];
  char          copy[8 * 1024];
  char          buf[8 * 1024];
  const char*   why = "no reason";
  CorAlloc      ka;
  CorJson       cj;

  snprintf(copy, sizeof(copy), "%s", fragment);
  corAllocBufferInit(&ka, buf, sizeof(buf), 16 * 1024, NULL, "test");
  corJsonCreate(&cj, &ka);

  int len = loraLppEncode(corJsonParse(&cj, copy), bytes, size, &why);

  corAllocBufferReset(&ka, false);
  if (len == -1)
    return why;
  hex[0] = 0;
  for (int ix = 0; ix < len; ix++)
    snprintf(&hex[2 * ix], 3, "%02x", bytes[ix]);
  return hex;
}

COR_TEST(lppActuators)
{
  const char* badName    = "an LPP actuator's name ends in its channel, 0-255 (digital_out_3)";
  const char* badDigital = "a digital_out value is an integer, 0-255";
  const char* badAnalog  = "an analog_out value is -327.68 to 327.67";
  const char* nothing    = "nothing an LPP frame can write - a Cayenne LPP actuator is digital_out_<channel> or analog_out_<channel>";

  COR_CHECK_STR(encoded("{\"digital_out_4\":1}", 242),       "040101");
  COR_CHECK_STR(encoded("{\"digital_out_255\":255}", 242),   "ff01ff");
  COR_CHECK_STR(encoded("{\"digital_out_0\":true,\"digital_out_1\":false}", 242), "000101010100");
  COR_CHECK_STR(encoded("{\"digital_out_1\":2.0}", 242),     "010102");
  COR_CHECK_STR(encoded("{\"analog_out_5\":12.5}", 242),     "050304e2");
  COR_CHECK_STR(encoded("{\"analog_out_5\":-327.68}", 242),  "05038000");
  COR_CHECK_STR(encoded("{\"analog_out_5\":327.67}", 242),   "05037fff");
  COR_CHECK_STR(encoded("{\"analog_out_5\":-0.01}", 242),    "0503ffff");
  COR_CHECK_STR(encoded("{\"analog_out_5\":0.29}", 242),     "0503001d");                      // 0.29 * 100 is 28.999...
  COR_CHECK_STR(encoded("{\"@deviceId\":\"a\",\"temperature_1\":3,\"digital_out_1\":1}", 242), "010101");

  COR_CHECK_STR(encoded("{\"temperature_1\":3}", 242),       nothing);
  COR_CHECK_STR(encoded("{}", 242),                          nothing);
  COR_CHECK_STR(encoded("{\"digital_out_\":1}", 242),        badName);
  COR_CHECK_STR(encoded("{\"analog_out_\":1}", 242),         badName);
  COR_CHECK_STR(encoded("{\"digital_out_x\":1}", 242),       badName);
  COR_CHECK_STR(encoded("{\"digital_out_3x\":1}", 242),      badName);
  COR_CHECK_STR(encoded("{\"digital_out_ 3\":1}", 242),      badName);
  COR_CHECK_STR(encoded("{\"digital_out_+3\":1}", 242),      badName);
  COR_CHECK_STR(encoded("{\"digital_out_-1\":1}", 242),      badName);
  COR_CHECK_STR(encoded("{\"digital_out_256\":1}", 242),     badName);
  COR_CHECK_STR(encoded("{\"digital_out_1\":\"1\"}", 242),   "an LPP actuator's value is a number");
  COR_CHECK_STR(encoded("{\"digital_out_1\":null}", 242),    "an LPP actuator's value is a number");
  COR_CHECK_STR(encoded("{\"digital_out_1\":-1}", 242),      badDigital);
  COR_CHECK_STR(encoded("{\"digital_out_1\":256}", 242),     badDigital);
  COR_CHECK_STR(encoded("{\"digital_out_1\":1.5}", 242),     badDigital);
  COR_CHECK_STR(encoded("{\"digital_out_1\":1e300}", 242),   badDigital);
  COR_CHECK_STR(encoded("{\"analog_out_1\":327.68}", 242),   badAnalog);
  COR_CHECK_STR(encoded("{\"analog_out_1\":-327.69}", 242),  badAnalog);
  COR_CHECK_STR(encoded("{\"analog_out_1\":1e300}", 242),    badAnalog);
  COR_CHECK_STR(encoded("{\"analog_out_1\":-1e300}", 242),   badAnalog);
  COR_CHECK_STR(encoded("{\"analog_out_1\":1}", 3),          "the frame is too long");
  COR_CHECK_STR(encoded("{\"analog_out_1\":1}", 4),          "01030064");
  COR_CHECK_STR(encoded("{\"digital_out_1\":1}", 2),         "the frame is too long");
}



COR_TEST(rfc8949AppendixA)
{
  const char* v[][2] =
  {
    { "00", "0" }, { "01", "1" }, { "0a", "10" }, { "17", "23" }, { "1818", "24" }, { "1819", "25" }, { "1864", "100" },
    { "1903e8", "1000" }, { "1a000f4240", "1000000" }, { "1b000000e8d4a51000", "1000000000000" },
    { "20", "-1" }, { "29", "-10" }, { "3863", "-100" }, { "3903e7", "-1000" },
    { "1b7fffffffffffffff", "9223372036854775807" }, { "3b7fffffffffffffff", "-9223372036854775808" },
    { "f90000", "0" }, { "f93c00", "1" }, { "fb3ff199999999999a", "1.1" }, { "f93e00", "1.5" }, { "f97bff", "65504" },
    { "fa47c35000", "100000" }, { "f9c400", "-4" }, { "fbc010666666666666", "-4.1" },
    { "f97c00", "null" }, { "f97e00", "null" }, { "f9fc00", "null" }, { "fa7f800000", "null" }, { "fb7ff8000000000000", "null" },
    { "f4", "false" }, { "f5", "true" }, { "f6", "null" }, { "f7", "null" },
    { "c074323031332d30332d32315432303a30343a30305a", "\"2013-03-21T20:04:00Z\"" }, { "c11a514b67b0", "1363896240" },
    { "d74401020304", "\"AQIDBA==\"" }, { "d818456449455446", "\"ZElFVEY=\"" },
    { "40", "\"\"" }, { "4401020304", "\"AQIDBA==\"" },
    { "60", "\"\"" }, { "6161", "\"a\"" }, { "6449455446", "\"IETF\"" }, { "62225c", "\"\\\"\\\\\"" }, { "62c3bc", "\"\xc3\xbc\"" },
    { "80", "[]" }, { "83010203", "[1,2,3]" }, { "8301820203820405", "[1,[2,3],[4,5]]" },
    { "98190102030405060708090a0b0c0d0e0f101112131415161718181819", "[1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25]" },
    { "a0", "{}" }, { "a201020304", "{\"1\":2,\"3\":4}" }, { "a26161016162820203", "{\"a\":1,\"b\":[2,3]}" }, { "826161a161626163", "[\"a\",{\"b\":\"c\"}]" },
    { "a56161614161626142616361436164614461656145", "{\"a\":\"A\",\"b\":\"B\",\"c\":\"C\",\"d\":\"D\",\"e\":\"E\"}" },
    { "5f42010243030405ff", "\"AQIDBAU=\"" }, { "7f657374726561646d696e67ff", "\"streaming\"" },
    { "9fff", "[]" }, { "9f018202039f0405ffff", "[1,[2,3],[4,5]]" }, { "9f01820203820405ff", "[1,[2,3],[4,5]]" },
    { "83018202039f0405ff", "[1,[2,3],[4,5]]" }, { "83019f0203ff820405", "[1,[2,3],[4,5]]" },
    { "bf61610161629f0203ffff", "{\"a\":1,\"b\":[2,3]}" }, { "826161bf61626163ff", "[\"a\",{\"b\":\"c\"}]" }, { "bf6346756ef563416d7421ff", "{\"Fun\":true,\"Amt\":-2}" },
    { "a4 f4 01 f6 02 f93e00 03 1903e8 04", "{\"false\":1,\"null\":2,\"1.5\":3,\"1000\":4}" }, { "a1f501", "{\"true\":1}" }        // keys as text
  };

  for (int ix = 0; ix < (int) (sizeof(v) / sizeof(v[0])); ix++)
    COR_CHECK_STR(decoded(Cbor, v[ix][0]), v[ix][1]);

  // beyond 64 bits with a sign: a number all the same
  COR_CHECK(strtod(decoded(Cbor, "1bffffffffffffffff"), NULL) == 18446744073709551615.0);
  COR_CHECK(strtod(decoded(Cbor, "3bffffffffffffffff"), NULL) == -18446744073709551616.0);
  COR_CHECK(strtod(decoded(Cbor, "fb7e37e43c8800759c"), NULL) == 1.0e+300);

  // half floats that are not normalised: as numbers, not as the JSON text (its renderer has 9 decimals)
  CorAlloc    ka;
  char        buf[1024];
  const char* why;

  corAllocBufferInit(&ka, buf, sizeof(buf), 1024, NULL, "test");
  COR_CHECK(loraCborDecode(&ka, (const unsigned char*) "\xf9\x00\x01", 3, &why)->value.f == 5.960464477539063e-8);
  COR_CHECK(loraCborDecode(&ka, (const unsigned char*) "\xf9\x04\x00", 3, &why)->value.f == 0.00006103515625);
  corAllocBufferReset(&ka, false);
}



//
// RFC 8949, appendix F: not well-formed
//
COR_TEST(cborThatIsNone)
{
  const char* early      = "a CBOR item ends early";
  const char* earlyText  = "a CBOR string ends early";
  const char* badChunk   = "a CBOR string's chunk is not one";
  const char* reserved   = "a CBOR item with a reserved length";
  const char* badSimple  = "a CBOR simple value that is not false, true, null nor undefined";
  const char* v[][2] =
  {
    { "",         early },     { "18", early },     { "19", early },    { "1a", early },    { "1b", early },      { "1901", early }, { "1a0102", early }, { "1b01020304050607", early },
    { "38", early },           { "58", early },     { "78", early },    { "98", early },    { "9a01ff00", early }, { "b8", early },   { "d8", early },     { "f8", early },
    { "f900", early },         { "fa0000", early }, { "fb000000", early },
    { "41", earlyText },       { "61", earlyText }, { "5affffffff00", earlyText }, { "5bffffffffffffffff010203", earlyText }, { "7affffffff00", earlyText },
    { "7b7fffffffffffffff010203", earlyText },
    { "81", early },           { "818181818181818181", early }, { "8200", early }, { "a1", early }, { "a20102", early }, { "a100", early }, { "a2000000", early }, { "9bffffffffffffffff", early },
    { "c0", early },
    { "5f4100", earlyText },   { "7f6100", earlyText }, { "7f", earlyText },
    { "9f", early },           { "9f0102", early }, { "bf", early },    { "bf01020102", early }, { "819f", early }, { "9f8000", early },
    { "5f00ff", badChunk },    { "5f6100ff", badChunk }, { "7f4100ff", badChunk }, { "5f5f4100ffff", badChunk }, { "7f7f6100ffff", badChunk }, { "5f58", badChunk }, { "5f4501ff", badChunk },
    { "1c", reserved },        { "1d", reserved },  { "1e", reserved }, { "3c", reserved }, { "5e", reserved },   { "7c", reserved }, { "9d", reserved },  { "bc", reserved }, { "dc", reserved }, { "fc", reserved },
    { "f0", badSimple },       { "f3", badSimple }, { "e0", badSimple }, { "f8ff", badSimple }, { "f820", badSimple },
    { "f800", "a CBOR simple value below 32 in two bytes" }, { "f814", "a CBOR simple value below 32 in two bytes" }, { "f81f", "a CBOR simple value below 32 in two bytes" },
    { "63610062", "a CBOR text with a NUL in it" }, { "a1 63610062 01", "a CBOR text with a NUL in it" },
    { "0000",     "bytes after the CBOR item" },
    { "8181818181818181818181818181818100", "[[[[[[[[[[[[[[[[0]]]]]]]]]]]]]]]]" }, { "818181818181818181818181818181818100", "CBOR nested deeper than 16" }
  };

  for (int ix = 0; ix < (int) (sizeof(v) / sizeof(v[0])); ix++)
    COR_CHECK_STR(decoded(Cbor, v[ix][0]), v[ix][1]);

  //
  // An item cut anywhere is none
  //
  const char    item[] = "\xbf\x63" "Fun\xf5\x63" "Amt\x21\x61" "a\x9f\x19\x03\xe8\xfb\x40\x10\x66\x66\x66\x66\x66\x66\xff\x61" "b\x5f\x42\x01\x02\x43\x03\x04\x05\xff\x61" "c\xa1\x01\x78\x03" "xyz\xff";
  int           len    = sizeof(item) - 1;

  COR_CHECK_STR(bytesDecoded(Cbor, item, len), "{\"Fun\":true,\"Amt\":-2,\"a\":[1000,4.1],\"b\":\"AQIDBAU=\",\"c\":{\"1\":\"xyz\"}}");
  for (int cut = 0; cut < len; cut++)
    COR_CHECK((bytesDecoded(Cbor, item, cut)[0] == 'a'));
}



COR_TEST(base64)
{
  const char* v[][2] = { { "", "" }, { "f", "Zg==" }, { "fo", "Zm8=" }, { "foo", "Zm9v" }, { "foob", "Zm9vYg==" }, { "fooba", "Zm9vYmE=" }, { "foobar", "Zm9vYmFy" } };
  const char* noneV[] = { "Z", "Zg==Z", "Zm9vY", "Zm9v!", "Zm 9v", "Zg=x", "Z\xe9==", "-_", "Z===" };
  CorAlloc    ka;
  char        buf[8 * 1024];
  int         len;

  corAllocBufferInit(&ka, buf, sizeof(buf), 16 * 1024, NULL, "test");

  for (int ix = 0; ix < (int) (sizeof(v) / sizeof(v[0])); ix++)
  {
    COR_CHECK_STR(loraBase64Encode(&ka, (const unsigned char*) v[ix][0], strlen(v[ix][0])), v[ix][1]);

    unsigned char* bytes = loraBase64Decode(&ka, v[ix][1], &len);
    COR_CHECK((bytes != NULL) && (len == (int) strlen(v[ix][0])) && (memcmp(bytes, v[ix][0], len) == 0));
  }
  COR_CHECK(memcmp(loraBase64Decode(&ka, "Zg", &len), "f", 1) == 0);                           // no padding: taken
  COR_CHECK(memcmp(loraBase64Decode(&ka, "+/A9", &len), "\xfb\xf0\x3d", 3) == 0);

  for (int ix = 0; ix < (int) (sizeof(noneV) / sizeof(noneV[0])); ix++)
    COR_CHECK(loraBase64Decode(&ka, noneV[ix], &len) == NULL);

  unsigned int seed = 5;
  for (int round = 0; round < 2000; round++)
  {
    unsigned char bytes[64];
    int           size = rand_r(&seed) % 65;

    for (int ix = 0; ix < size; ix++)
      bytes[ix] = rand_r(&seed);
    unsigned char* back = loraBase64Decode(&ka, loraBase64Encode(&ka, bytes, size), &len);
    COR_CHECK((len == size) && (memcmp(back, bytes, size) == 0));
  }
  corAllocBufferReset(&ka, false);
}



COR_TEST(flat)
{
  CorAlloc ka;
  CorJson  cj;
  char     buf[8 * 1024];
  char     text[] = "{\"a\":1,\"b\":{\"c\":{\"d\":2},\"e\":[{\"f\":3}],\"g\":{}},\"h\":null}";
  char     json[256];

  corAllocBufferInit(&ka, buf, sizeof(buf), 16 * 1024, NULL, "test");
  corJsonCreate(&cj, &ka);

  CorNode* recordP = corTreeObject(&ka, NULL);

  COR_CHECK(loraFlatten(&ka, recordP, corJsonParse(&cj, text), NULL));
  corJsonFastRender(recordP, json);
  COR_CHECK_STR(json, "{\"a\":1,\"b.c.d\":2,\"b.e\":[{\"f\":3}],\"h\":null}");
  corAllocBufferReset(&ka, false);
}



// -----------------------------------------------------------------------------
//
// Out of memory: the nth allocation from now on
//
static int  failAt = 0;
static bool failed = false;

static bool fails(void)
{
  if ((failAt == 0) || (--failAt > 0))
    return false;
  failed = true;
  return true;
}

static char*    allocFails(CorAlloc* kaP, unsigned long long size)                     { return fails() ? NULL : __real_corAlloc(kaP, size); }
static CorNode* objectFails(CorAlloc* kaP, const char* name)                           { return fails() ? NULL : __real_corTreeObject(kaP, name); }
static CorNode* arrayFails(CorAlloc* kaP, const char* name)                            { return fails() ? NULL : __real_corTreeArray(kaP, name); }
static CorNode* integerFails(CorAlloc* kaP, const char* name, long long i)             { return fails() ? NULL : __real_corTreeInteger(kaP, name, i); }
static CorNode* cloneFails(CorAlloc* kaP, CorNode* nodeP)                              { return fails() ? NULL : __real_corTreeClone(kaP, nodeP); }

static void mocks(bool on)
{
  corAllocMock       = on ? allocFails   : NULL;
  corTreeObjectMock  = on ? objectFails  : NULL;
  corTreeArrayMock   = on ? arrayFails   : NULL;
  corTreeIntegerMock = on ? integerFails : NULL;
  corTreeCloneMock   = on ? cloneFails   : NULL;
}

COR_TEST(noMemory)
{
  const unsigned char lpp[]   = "\x01\x00\x01" "\x01\x71\x00\x00\x00\x00\x00\x00";
  const unsigned char cbor[]  = "\xa3\x61" "a\x82\x01\x42\x01\x02\x05\xa0\x7f\x61" "b\xff\x7f\x61" "c\xff";
  CorAlloc            ka;
  CorJson             cj;
  char                buf[32 * 1024];
  const char*         why;
  int                 len;

  corAllocBufferInit(&ka, buf, sizeof(buf), 16 * 1024, NULL, "test");
  corJsonCreate(&cj, &ka);

  char     text[]  = "{\"a\":{\"b\":1}}";
  CorNode* objectP = corJsonParse(&cj, text);
  CorNode* intoP   = corTreeObject(&ka, NULL);

  mocks(true);

  for (int step = 0; step < 4; step++)
  {
    int n;
    for (n = 1; ; n++)
    {
      bool ok = false;

      failed = false;
      failAt = n;
      why    = NULL;
      switch (step)
      {
      case 0: ok = ((why = loraLppDecode(&ka, lpp, sizeof(lpp) - 1, intoP)) == NULL);              break;
      case 1: ok = (loraCborDecode(&ka, cbor, sizeof(cbor) - 1, &why) != NULL);                    break;
      case 2: ok = (loraFlatten(&ka, intoP, objectP, NULL) == true);                               break;
      case 3: ok = (loraBase64Decode(&ka, "Zg==", &len) != NULL) && (loraBase64Encode(&ka, lpp, 3) != NULL); break;
      }
      failAt = 0;
      COR_CHECK(ok == (failed == false));
      if (failed == false)
        break;
      if (step < 2)
        COR_CHECK_STR(why, "out of memory");
    }
    COR_CHECK(n > 2);                                 // each has more than one thing to fail
  }

  mocks(false);
  corAllocBufferReset(&ka, false);
}
