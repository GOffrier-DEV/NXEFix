/* FLAC and Ogg Opus to 16 bit stereo, pulled in small pieces. The decoders are FFmpeg's (LGPL 2.1+), see README.md.
   One file at a time. */
#ifndef MC_H
#define MC_H
#ifdef __cplusplus
extern "C" {
#endif
typedef struct McIo {
    void* h;
    int (*read)(void* h, unsigned char* to, int n);     /* short only at the end of the file */
    int (*seek)(void* h, unsigned at);                  /* from the start; 0 = failed */
    unsigned size;                                      /* 0 = unknown: no seeking */
} McIo;
typedef struct Mc Mc;
Mc* mc_open(const McIo* io);                            /* the file is at its start; NULL: not one we can play */
int mc_rate(const Mc*);
int mc_read(Mc*, short* to, int frames);                /* stereo frames written; 0 at the end */
int mc_seek(Mc*, unsigned ms);                          /* 0 = failed, the position is unchanged or at the start */
void mc_close(Mc*);
#ifdef __cplusplus
}
#endif
#endif
