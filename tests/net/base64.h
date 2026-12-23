#pragma once
#include "Arduino.h"
struct base64 { static String encode(const String& s, bool = true) { return "(" + s + ")"; } };  // readable in the test
