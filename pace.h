// When the player's thread may push games aside. It normally stays at its own low priority, where a busy core leaves
// it about a sixteenth of the time. How much music is waiting: xam's count of its buffers, and the clock. It has 16
// of 32 KB and asks for the next one as soon as one is played.
#pragma once
struct Pace {
    int ahead;                  // microseconds of music waiting at `at`
    unsigned at;                // ms clock
    int full, period;           // ms in 15 buffers, in one
    bool filling;               // the song (or a jump in it) is starting
    bool high, counted;
    int lowest, raised;         // for the log
};
inline void PaceReset(Pace& p, unsigned now, int bytesPerSecond)
{
    p.period = 32768 * 1000 / bytesPerSecond;
    p.full = p.period * 15;
    p.ahead = 0;
    p.at = now;
    p.filling = true;
}
inline int PaceNow(const Pace& p, unsigned now)             // microseconds
{
    unsigned t = now - p.at;
    if (p.filling) return p.ahead;
    return t < 100000 && p.ahead > (int)t * 1000 ? p.ahead - (int)t * 1000 : 0;
}
// buffers: how many xam has made, with the one that plays. That decides, the clock only says how far that one is: in a pause it runs on
inline void PaceEnter(Pace& p, unsigned now, int buffers)
{
    const int one = p.period * 1000;
    p.ahead = PaceNow(p, now);
    if (p.ahead < (buffers - 1) * one) p.ahead = (buffers - 1) * one;
    if (p.ahead > buffers * one) p.ahead = buffers * one;
    p.at = now;
}
inline void PaceMade(Pace& p, unsigned now, int us)
{
    p.ahead = PaceNow(p, now) + us;
    if (p.ahead > (p.full + p.period) * 1000) p.ahead = (p.full + p.period) * 1000;
    p.at = now;
    if (p.filling && p.ahead >= p.period * 5000) p.filling = false;    // it starts playing after four
    if (!p.filling && p.ahead / 1000 < p.lowest) p.lowest = p.ahead / 1000;
    if (p.high && !p.counted && p.ahead / 1000 < p.full * 2 / 3) { p.raised++; p.counted = true; }     // a pause raises it too
}
// Raised: how long to rest, in ms, after a piece of so much music that took so long
inline int PaceRest(int music, int took) { int r = music * 4 / 5 - took; return r > 1 ? r : 1; }
// true: change to p.high. Raised below a third, until two thirds are there again
inline bool PaceDecide(Pace& p, unsigned now)
{
    int a = PaceNow(p, now) / 1000;
    bool high = p.high ? a < p.full * 2 / 3 : a < p.full / 3;
    if (high == p.high) return false;
    p.high = high;
    p.counted = false;
    return true;
}
