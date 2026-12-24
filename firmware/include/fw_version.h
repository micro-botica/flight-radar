// Version of this firmware, for example "v1.2.0".
//
// The release workflow (.github/workflows/release.yml) sets FW_VERSION from
// the Git tag. Every other build is a development build.

#pragma once

#ifndef FW_VERSION
#define FW_VERSION "dev"
#endif

// Build date as the compiler writes it, "Dec 24 2026". It is the day the file
// that uses it was compiled, in the time zone of that computer (UTC for a
// release). A local build that reuses old files can show an older date.
#define FW_BUILD_DATE __DATE__
