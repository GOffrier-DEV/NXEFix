// When the player's thread may push games aside. It normally stays at its own low priority, where a busy core leaves
// it about a sixteenth of the time. How much music is waiting is worked out from the calls to Decode: xam has 16
// buffers of 32 KB and asks for the next one as soon as one is played.
#pragma once
struct Pace {
    int ahead;                  // microseconds of music waiting at `at`
    unsigned at;                // ms clock
    unsigned entered, left;     // the last Decode
    int full, period;           // ms in 15 buffers, in one
    bool filling;               // the song (or a jump in it) is starting
    bool high;
    unsigned since;             // when it was last raised
    int lowest, raised;         // for the log
};
inline void PaceReset(Pace& p, unsigned now, int bytesPerSecond)
{
    p.period = 32768 * 1000 / bytesPerSecond;
    p.full = p.period * 15;
    p.ahead = 0;
    p.at = p.entered = p.left = now;
    p.filling = true;
}
inline int PaceNow(const Pace& p, unsigned now)             // microseconds
{
    unsigned t = now - p.at;
    if (p.filling) return p.ahead;
    return t < 100000 && p.ahead > (int)t * 1000 ? p.ahead - (int)t * 1000 : 0;
}
inline void PaceEnter(Pace& p, unsigned now)
{
    p.ahead = PaceNow(p, now);
    // A pause looks like falling behind, and raises the priority. Raised all the while, a long wait since the last
    // call can only be one for a free buffer: they are all full. (At low priority it may just not have got to run.)
    if (!p.filling && p.high && (int)(p.left - p.since) >= 0 && now - p.left >= 40 && now - p.entered <= (unsigned)p.period * 3 / 2) p.ahead = p.full * 1000;
    p.at = p.entered = now;
}
inline void PaceMade(Pace& p, unsigned now, int us)
{
    p.ahead = PaceNow(p, now) + us;
    if (p.ahead > (p.full + p.period) * 1000) p.ahead = (p.full + p.period) * 1000;
    p.at = now;
    if (p.filling && p.ahead >= p.period * 5000) p.filling = false;    // it starts playing after four
    if (!p.filling && p.ahead / 1000 < p.lowest) p.lowest = p.ahead / 1000;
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
    if (high) { p.raised++; p.since = now; }
    return true;
}
