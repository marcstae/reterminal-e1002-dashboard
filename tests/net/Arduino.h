// Just enough Arduino to run net.cpp and the core's real HTTPClient, String and Stream on the Mac (test_net.py).
#pragma once
#include <algorithm>
#include <ctype.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <functional>
#include <map>
#include <string>
#define PROGMEM
#define PSTR(s) (s)
#define PGM_P const char*
#define pgm_read_byte(p) (*(const unsigned char*)(p))
#define strlen_P strlen
#define memcpy_P memcpy
#define strcpy_P strcpy
#define strcmp_P strcmp
#define strncpy_P strncpy
#define log_v(...)
#define log_d(...)
#define log_i(...)
#define log_w(...)
#define log_e(...)
#define ps_realloc realloc
typedef uint8_t byte;
using std::min;
#define isDigit isdigit
unsigned long millis();
void delay(uint32_t ms);
inline void yield() {}
extern "C" {
char* ltoa(long v, char* s, int base);
char* ultoa(unsigned long v, char* s, int base);
char* lltoa(long long v, char* s, int base);
char* ulltoa(unsigned long long v, char* s, int base);
char* utoa(unsigned v, char* s, int base);
char* itoa(int v, char* s, int base);
char* dtostrf(double v, signed char width, unsigned char prec, char* s);
}
#include "WString.h"
#include "Print.h"
#include "Stream.h"
extern Print& Serial;
class IPAddress {};
