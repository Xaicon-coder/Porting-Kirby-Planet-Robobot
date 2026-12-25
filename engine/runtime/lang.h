// The interface's language: Italian on a system in Italian, else English (PLANETPORT_LINGUA=it|en chooses). The
// launcher and the in-game menu use it; the game's own language is services/cfg.cpp's.
#pragma once
#include <string>
#include <ctime>

namespace lang {
bool italian();
const char *T(const char *it, const char *en);
std::string date(const char *fmt, const tm &t);  // strftime, with this language's names for %a, %b and %B
}  // namespace lang
