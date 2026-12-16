// CASIC $PCAS command support for the ATGM336H-6N (AT6668) GNSS on the Cap
// LoRa-1262. Pure C++17, no Arduino, no heap: build one command at a time.
// The NMEA 0183 checksum is the XOR of every character between '$' and '*',
// written as two uppercase hex digits.
#pragma once

#include <stddef.h>
#include <stdint.h>

namespace cm::gps {

// XOR checksum of the sentence body: the text between '$' and '*'.
uint8_t sentenceChecksum(const char* body);

// Writes "$<body>*CS\0" into out (CS = sentenceChecksum(body), uppercase hex).
// Returns false and leaves out untouched when the sentence plus NUL does not
// fit in cap bytes.
bool buildSentence(const char* body, char* out, size_t cap);

}  // namespace cm::gps