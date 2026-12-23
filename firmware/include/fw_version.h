// Version of this firmware, for example "v1.2.0".
//
// The release workflow (.github/workflows/release.yml) sets FW_VERSION from
// the Git tag. Every other build is a development build.

#pragma once

#ifndef FW_VERSION
#define FW_VERSION "dev"
#endif
