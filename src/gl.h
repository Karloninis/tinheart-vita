// One GL header for both builds: vitaGL on the Vita, GLES2 (Mesa) for the headless desktop test build.
#pragma once
#ifdef __vita__
#include <vitaGL.h>
#else
#include <GLES2/gl2.h>
#endif
