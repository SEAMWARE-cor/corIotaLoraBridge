//
// FILE            loraTest.c
//
// Copyright 2026 Seamware
// SPDX-License-Identifier: Apache-2.0
//
#include <arpa/inet.h>                                // htonl
#include <netinet/in.h>                               // sockaddr_in
#include <poll.h>                                     // poll
#include <pthread.h>                                  // pthread_create, pthread_mutex_*
#include <stdarg.h>                                   // va_list
#include <stdio.h>                                    // snprintf, remove
#include <stdlib.h>                                   // mkstemp
#include <string.h>                                   // memcpy, strlen
#include <sys/socket.h>                               // socket, bind, listen, accept, recv, send
#include <time.h>                                     // nanosleep
#include <unistd.h>                                   // write, close

#include "loraTest.h"                                 // Own interface

extern void bridgeRegister(BridgeDriver* driverP);

BridgeDriver driver;
int          mqttPort = 0;

static int              listenFd;
static volatile int     connack;
static int              clientV[8];                   // the connections
static int              clients = 0;
static char             lineV[64][1024];              // what was sent and is not read
static int              linesIn  = 0;
static int              linesOut = 0;
static pthread_mutex_t  mutex    = PTHREAD_MUTEX_INITIALIZER;



int driverInit(const char* config)
{
  char file[] = "/tmp/loraTestXXXXXX";

  if (config != NULL)
  {
    char text[8 * 1024];
    int  len = snprintf(text, sizeof(text), config, mqttPort, mqttPort);
    int  fd  = mkstemp(file);

    COR_CHECK_INT(write(fd, text, len), len);
    close(fd);
  }

  driver            = (BridgeDriver) { 0 };
  driver.abiVersion = BRIDGE_ABI_VERSION;
  bridgeRegister(&driver);

  int r = driver.init((config != NULL) ? file : NULL, &testBroker);

  if (config != NULL)
    remove(file);
  return r;
}



static void line(const char* format, ...)
{
  va_list args;

  pthread_mutex_lock(&mutex);
  va_start(args, format);
  vsnprintf(lineV[linesIn++ % 64], sizeof(lineV[0]), format, args);
  va_end(args);
  pthread_mutex_unlock(&mutex);
}



const char* mqttNext(int ms)
{
  static char text[1024];

  for (;; ms--)
  {
    bool there;

    pthread_mutex_lock(&mutex);
    if ((there = (linesOut < linesIn)) == true)
      memcpy(text, lineV[linesOut++ % 64], sizeof(text));
    pthread_mutex_unlock(&mutex);

    if (there)
      return text;
    if (ms <= 0)
      return "";

    struct timespec ts = { 0, 1000000 };
    nanosleep(&ts, NULL);
  }
}



//
// packetRead - an MQTT packet: its first byte, or -1; its content in buf, *lenP long
//
static int packetRead(int fd, unsigned char* buf, int size, int* lenP)
{
  unsigned char first, b;
  int           len = 0;

  if (recv(fd, &first, 1, MSG_WAITALL) != 1)
    return -1;
  for (int shift = 0; ; shift += 7)
  {
    if (recv(fd, &b, 1, MSG_WAITALL) != 1)
      return -1;
    len |= (b & 0x7F) << shift;
    if ((b & 0x80) == 0)
      break;
  }
  if ((len >= size) || ((len > 0) && (recv(fd, buf, len, MSG_WAITALL) != len)))
    return -1;
  buf[len] = 0;
  *lenP = len;
  return first;
}



//
// text - an MQTT string at *atP
//
static const char* text(unsigned char* buf, int* atP, char* out)
{
  int len = (buf[*atP] << 8) | buf[*atP + 1];

  memcpy(out, &buf[*atP + 2], len);
  out[len] = 0;
  *atP += 2 + len;
  return out;
}



static void* serverThread(void* arg)
{
  unsigned char buf[4096];
  char          s1[1024], s2[1024];

  (void) arg;

  for (;;)
  {
    struct pollfd pollV[9] = { { .fd = listenFd, .events = POLLIN } };
    int           n        = 1;

    pthread_mutex_lock(&mutex);
    for (int ix = 0; ix < clients; ix++)
      pollV[n++] = (struct pollfd) { .fd = clientV[ix], .events = POLLIN };
    pthread_mutex_unlock(&mutex);

    if (poll(pollV, n, 20) <= 0)
      continue;

    if (pollV[0].revents != 0)
    {
      int fd = accept(listenFd, NULL, NULL);

      pthread_mutex_lock(&mutex);
      clientV[clients++] = fd;
      pthread_mutex_unlock(&mutex);
    }

    for (int ix = 1; ix < n; ix++)
    {
      if (pollV[ix].revents == 0)
        continue;

      int fd = pollV[ix].fd;
      int len;
      int first = packetRead(fd, buf, sizeof(buf), &len);
      int at    = 2;

      if ((first == -1) || ((first >> 4) == 14))      // gone, or DISCONNECT
      {
        pthread_mutex_lock(&mutex);
        for (int cx = 0; cx < clients; cx++)
        {
          if (clientV[cx] == fd)
            clientV[cx] = clientV[--clients];
        }
        close(fd);
        pthread_mutex_unlock(&mutex);
        continue;
      }

      switch (first >> 4)
      {
      case 1:                                         // CONNECT: "MQTT" 4 <flags> <keepalive> <client id> [<username>] [<password>]
        at = 10;
        text(buf, &at, s1);
        if (buf[7] & 0x80)
        {
          text(buf, &at, s1);
          line("CONNECT %s %s", s1, (buf[7] & 0x40) ? text(buf, &at, s2) : "-");
        }
        else
          line("CONNECT");
        send(fd, (unsigned char[]) { 0x20, 2, 0, connack }, 4, MSG_NOSIGNAL);
        break;

      case 3:                                         // PUBLISH, QoS 1
        at = 0;
        text(buf, &at, s1);
        send(fd, (unsigned char[]) { 0x40, 2, buf[at], buf[at + 1] }, 4, MSG_NOSIGNAL);
        line("PUBLISH %s %s", s1, &buf[at + 2]);
        break;

      case 8:
        send(fd, (unsigned char[]) { 0x90, 3, buf[0], buf[1], 1 }, 5, MSG_NOSIGNAL);
        line("SUBSCRIBE %s", text(buf, &at, s1));
        break;

      case 10:
        send(fd, (unsigned char[]) { 0xB0, 2, buf[0], buf[1] }, 4, MSG_NOSIGNAL);
        line("UNSUBSCRIBE %s", text(buf, &at, s1));
        break;
      }
    }
  }

  return NULL;
}



void mqttOpen(int _connack)
{
  struct sockaddr_in a   = { .sin_family = AF_INET, .sin_addr.s_addr = htonl(INADDR_LOOPBACK) };
  socklen_t          len = sizeof(a);
  pthread_t          tid;

  connack  = _connack;
  listenFd = socket(AF_INET, SOCK_STREAM, 0);
  COR_CHECK_INT(bind(listenFd, (struct sockaddr*) &a, sizeof(a)), 0);
  COR_CHECK_INT(listen(listenFd, 8), 0);
  getsockname(listenFd, (struct sockaddr*) &a, &len);
  mqttPort = ntohs(a.sin_port);
  pthread_create(&tid, NULL, serverThread, NULL);     // until the test's process ends
  pthread_detach(tid);
}



void mqttRefuse(int _connack)
{
  connack = _connack;
}



void mqttPublish(const char* topic, const void* payload, int len)
{
  static unsigned char buf[256 * 1024];
  int                  topicLen  = strlen(topic);
  int                  remaining = 2 + topicLen + len;
  int                  at        = 0;

  buf[at++] = 0x30;
  do
  {
    buf[at++]   = (remaining & 0x7F) | ((remaining > 127) ? 0x80 : 0);
    remaining >>= 7;
  } while (remaining > 0);
  buf[at++] = topicLen >> 8;
  buf[at++] = topicLen & 0xFF;
  memcpy(&buf[at], topic, topicLen);
  at += topicLen;
  if (len > 0)
    memcpy(&buf[at], payload, len);
  at += len;

  pthread_mutex_lock(&mutex);
  for (int ix = 0; ix < clients; ix++)
    COR_CHECK_INT(send(clientV[ix], buf, at, MSG_NOSIGNAL), at);
  pthread_mutex_unlock(&mutex);
}



void mqttDrop(void)
{
  pthread_mutex_lock(&mutex);
  for (int ix = 0; ix < clients; ix++)
    shutdown(clientV[ix], SHUT_RDWR);
  pthread_mutex_unlock(&mutex);
}



void driverStart(void)
{
  mqttOpen(0);
  COR_CHECK_INT(driverInit("{ \"iotalora\": { \"servers\": { \"ttn\": { \"kind\": \"ttn\",        \"uri\": \"mqtt://127.0.0.1:%d\" },"
                                                        " \"cs\":  { \"kind\": \"chirpstack\", \"uri\": \"mqtt://127.0.0.1:%d/\" } } } }"), BRIDGE_OK);
  COR_CHECK_STR(mqttNext(5000), "CONNECT");
  COR_CHECK_STR(mqttNext(5000), "CONNECT");
}
