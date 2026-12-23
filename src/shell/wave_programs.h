/* The scene's shader programs. Many of its passes use the same one, and drivers
 * take seconds for all: each is compiled once, on several threads the first
 * time, and the driver's result is kept in the user's cache directory. */
#ifndef ZRN_XMB_WAVE_PROGRAMS_H
#define ZRN_XMB_WAVE_PROGRAMS_H
#include <QByteArray>
#include <string>

namespace programs {
/* Makes a program out of the sources; false and a text when that fails. */
bool link(unsigned program, const QByteArray &vertex, const QByteArray &fragment, std::string &log);
/* While on, link() on this thread only notes what is asked for, except for the
 * first: the simulation draws with that while it is set up ... */
void collect(bool on);
/* ... and this works the notes off, on any number of threads with a context each. */
void compile();
/* The file with the results; a driver it was not made for ignores it. */
bool load();
void save();
}
#endif
