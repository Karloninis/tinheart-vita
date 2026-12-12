// Builds a GL program from GLSL sources. On the Vita, vitaGL compiles GLSL at run time (slow: a big part of the
// start-up), so each program it builds is also kept in ux0:data/tinheart/cache (glGetProgramBinary); the next start
// loads it back with glProgramBinary instead of compiling again. A cached copy that doesn't link is compiled afresh.
// plat::cachePrepare (Game::init) empties the cache whenever the game's version changes.
#pragma once
#include "gl.h"
#include <string>

GLuint buildProgram(const char* tag, const std::string& vs, const std::string& fs);
