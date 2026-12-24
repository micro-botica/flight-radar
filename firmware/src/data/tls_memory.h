#pragma once

// Keeps two blocks of internal memory aside for the large buffers of the TLS
// library. Every HTTPS connection needs two blocks of almost 17 kB. Without
// this there is not always a free block of that size right after another
// connection closed, and then the request fails with "SSL - Memory allocation
// failed" (issue #227). HttpsGet runs one request at a time, so one pair is
// enough; anything else falls back to the normal internal memory.
//
// Do not move these buffers to PSRAM: the picture lives there too, and the
// extra traffic makes it shift sideways for a moment (tried on the board, see
// also issue #173).
//
// Call once from setup(), before Wi-Fi starts.
void tlsReserveMemory();
