#include "mc.h"
#include <string.h>
#include <libavcodec/avcodec.h>
#include <libavutil/mem.h>

extern const struct FFCodec ff_flac_decoder, ff_opus_decoder;
#define PAD AV_INPUT_BUFFER_PADDING_SIZE

struct Mc {
    McIo io;
    uint32_t pos;               /* file position */
    int opus, rate, ch;
    int64_t total, cur, skip;   /* samples: of the file (0 unknown), next one out, still to drop */
    AVCodecContext* c;
    AVFrame* f;
    AVPacket* p;
    int off, avail;             /* what is left of the decoded frame */
    uint8_t* b;                 /* FLAC: read ahead; Opus: the packet */
    int cap, n, eof;
    uint32_t data;              /* first audio byte (FLAC) or page (Opus) */
    int maxbs;                  /* FLAC: samples in a block at most */
    uint16_t crc[256];
    uint8_t seg[255];           /* Opus: page being read */
    int ns, si, preskip;
    int streams, keep;          /* Opus: in the file, and which of them are heard (bits); keep 0: all, as they are */
    uint32_t serial;
};

static uint32_t l32(const uint8_t* p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
static uint32_t l16(const uint8_t* p) { return p[0] | p[1] << 8; }
static int get(Mc* m, uint8_t* b, int n)
{
    int g = n > 0 ? m->io.read(m->io.h, b, n) : 0;
    if (g < 0) g = 0;
    m->pos += g;
    return g;
}
static int go(Mc* m, uint32_t at)
{
    if (at > 0x7FFFFFFF || !m->io.seek(m->io.h, at)) return 0;
    m->pos = at;
    return 1;
}

static int open_dec(Mc* m, const void* codec, const uint8_t* ex, int n)
{
    AVCodecContext* c = avcodec_alloc_context3((const AVCodec*)codec);
    if (!c) return 0;
    m->c = c;
    if (!(c->extradata = av_mallocz(n + PAD))) return 0;
    memcpy(c->extradata, ex, n);
    c->extradata_size = n;
    c->sample_rate = m->rate;
    c->ch_layout.nb_channels = m->ch;
    if (avcodec_open2(c, (const AVCodec*)codec, 0) < 0) { avcodec_free_context(&m->c); return 0; }
    return 1;
}

/* one packet in, at most one frame out; bad packets give nothing */
static void feed(Mc* m, uint8_t* b, int n)
{
    int s, k;
    m->off = m->avail = 0;
    m->p->data = b;
    m->p->size = n;
    if (avcodec_send_packet(m->c, m->p) < 0 || avcodec_receive_frame(m->c, m->f) < 0) return;
    s = m->f->nb_samples;
    k = m->skip < s ? (int)m->skip : s;
    m->skip -= k;
    s -= k;
    if (m->total && s > m->total - m->cur) s = m->total > m->cur ? (int)(m->total - m->cur) : 0;
    m->off = k;
    m->avail = s;
}

/* ---- FLAC ---- */
/* Parses a frame header. Returns its length with the position and block size, or 0. */
static int flac_header(const Mc* m, const uint8_t* b, int n, int64_t* at, int* bs)
{
    static const uint16_t kBs[16] = { 0, 192, 576, 1152, 2304, 4608, 0, 0, 256, 512, 1024, 2048, 4096, 8192, 16384, 32768 };
    int i, k, x, len;
    uint64_t v;
    unsigned crc = 0;
    if (n < 6 || b[0] != 0xFF || (b[1] & 0xFE) != 0xF8 || !(b[2] >> 4) || (b[2] & 15) == 15 || (b[3] >> 4) > 10 || (b[3] & 1)) return 0;
    x = b[4];
    if (x < 0x80) { v = x; k = 0; }
    else {
        for (k = 0; k < 7 && (x << k & 0x80); k++) ;
        if (k < 2) return 0;
        v = k == 7 ? 0 : x & (0x7F >> k);
        k--;
    }
    if (n < 5 + k + 5) return 0;
    for (i = 0; i < k; i++) { if ((b[5 + i] & 0xC0) != 0x80) return 0; v = v << 6 | (b[5 + i] & 63); }
    len = 5 + k;
    x = b[2] >> 4;
    *bs = kBs[x];
    if (x == 6) *bs = b[len++] + 1;
    else if (x == 7) { *bs = (b[len] << 8 | b[len + 1]) + 1; len += 2; }
    x = b[2] & 15;
    if (x == 12) len++; else if (x >= 13) len += 2;
    for (i = 0; i < len; i++) { crc ^= b[i]; for (k = 0; k < 8; k++) crc = crc & 0x80 ? (crc << 1 ^ 0x07) & 255 : crc << 1; }
    if (crc != b[len]) return 0;
    *at = b[1] & 1 ? (int64_t)v : (int64_t)v * m->maxbs;
    return len + 1;
}

static int flac_open(Mc* m)     /* after "fLaC" */
{
    uint8_t h[4], si[34];
    int last = 0, have = 0, i, k, bps;
    int64_t worst;
    for (i = 0; !last; i++) {
        int t, n;
        if (i == 128 || get(m, h, 4) < 4) return 0;     /* a zero-filled file has empty blocks to its end */
        last = h[0] >> 7;
        t = h[0] & 127;
        n = h[1] << 16 | h[2] << 8 | h[3];
        if (t == 0 && n == 34) { if (get(m, si, 34) < 34) return 0; have = 1; }
        else if (!go(m, m->pos + n)) return 0;
    }
    if (!have) return 0;
    m->data = m->pos;
    m->maxbs = si[2] << 8 | si[3];
    m->rate = si[10] << 12 | si[11] << 4 | si[12] >> 4;
    m->ch = ((si[12] >> 1) & 7) + 1;
    bps = ((si[12] & 1) << 4 | si[13] >> 4) + 1;
    m->total = (int64_t)(si[13] & 15) << 32 | (uint32_t)((uint32_t)si[14] << 24 | si[15] << 16 | si[16] << 8 | si[17]);
    if (m->maxbs < 16 || m->maxbs * m->ch > 131072 || m->rate < 4000) return 0;     /* more would take over 1.2 MB, of the 5 that the system has free */
    worst = (int64_t)m->maxbs * m->ch * ((bps + 8) / 8) + 64;
    k = si[7] << 16 | si[8] << 8 | si[9];
    m->cap = (int)(k <= 0 || k > worst ? worst : k) + 16;
    if (m->cap < 8192) m->cap = 8192;
    if (!(m->b = av_malloc(m->cap + PAD))) return 0;
    for (i = 0; i < 256; i++) {
        unsigned c = i << 8;
        for (k = 0; k < 8; k++) c = c & 0x8000 ? c << 1 ^ 0x8005 : c << 1;
        m->crc[i] = (uint16_t)c;
    }
    return open_dec(m, &ff_flac_decoder, si, 34);
}

static int flac_next(Mc* m)     /* 0 at the end */
{
    uint8_t* b = m->b;
    unsigned c = 0;
    int i, end = 0, n;
    if (!m->eof) {
        i = get(m, b + m->n, m->cap - m->n);
        if (i < m->cap - m->n) m->eof = 1;
        m->n += i;
    }
    n = m->n;
    if (n < 10) return 0;
    if (b[0] == 0xFF && (b[1] & 0xFE) == 0xF8)
        /* a frame ends where the running CRC-16 is zero and a sync code follows */
        for (i = 0; i < n; i++) {
            c = (c << 8 & 0xFFFF) ^ m->crc[c >> 8 ^ b[i]];
            if (!c && i > 8 && (i + 1 == n ? m->eof || n == m->cap : b[i + 1] == 0xFF && (i + 2 >= n || (b[i + 2] & 0xFE) == 0xF8))) { end = i + 1; break; }
        }
    if (!end && m->total) {     /* the last frame, with something else behind it (ID3v1, APE): the decoder finds its end */
        int64_t at;
        int bs;
        if (flac_header(m, b, n, &at, &bs) && at < m->total && at + bs >= m->total) end = n;
    }
    if (end) {
        uint8_t save[PAD];
        int k = n - end < PAD ? n - end : PAD;
        memcpy(save, b + end, k);
        memset(b + end, 0, PAD);
        feed(m, b, end);
        memcpy(b + end, save, k);
    } else {
        for (end = 1; end + 1 < n && !(b[end] == 0xFF && (b[end + 1] & 0xFE) == 0xF8); end++) ;
        m->off = m->avail = 0;
    }
    m->n -= end;
    memmove(b, b + end, m->n);
    return 1;
}

/* ---- Ogg Opus ---- */
static int resync(Mc* m, uint32_t from)     /* to the next page at or after a file position */
{
    uint8_t b[512];
    int n = 0, i, g, want;
    if (!go(m, from)) return 0;
    for (;;) {
        want = sizeof(b) - n;
        g = get(m, b + n, want);
        n += g;
        for (i = 0; i + 4 <= n; i++) if (b[i] == 'O' && !memcmp(b + i, "OggS", 4)) return go(m, m->pos - n + i);
        if (g < want) return 0;
        memmove(b, b + n - 3, 3);
        n = 3;
    }
}

static int page(Mc* m, int64_t* granule, int* flags)    /* header of the page at the file position; other streams are passed over */
{
    uint8_t h[27];
    for (;;) {
        int i, t = 0;
        if (get(m, h, 27) < 27) return 0;
        if (memcmp(h, "OggS", 4)) {                     /* damaged: go on at the next one */
            if (!resync(m, m->pos - 26)) return 0;
            continue;
        }
        m->ns = h[26];
        m->si = 0;
        if (get(m, m->seg, m->ns) < m->ns) return 0;
        *granule = (int64_t)((uint64_t)l32(h + 10) << 32 | l32(h + 6));
        *flags = h[5];
        if (!m->serial) m->serial = l32(h + 14);
        if (l32(h + 14) == m->serial) return 1;
        for (i = 0; i < m->ns; i++) t += m->seg[i];
        if (!go(m, m->pos + t)) return 0;
    }
}

/* the next packet into b, its size in n (0 when store is 0); 0 at the end */
static int packet(Mc* m, int store)
{
    m->n = 0;
    for (;;) {
        int t = 0, z = 255;
        if (m->si >= m->ns) {
            int64_t g;
            int flags;
            if (!page(m, &g, &flags)) return 0;
        }
        while (m->si < m->ns && z == 255) t += z = m->seg[m->si++];
        if (store) {
            if (m->n + t > m->cap) {
                uint8_t* q;
                if (m->n + t > 1 << 18) return 0;
                q = av_realloc(m->b, m->n + t + 4096 + PAD);
                if (!q) return 0;
                m->b = q;
                m->cap = m->n + t + 4096;
            }
            if (get(m, m->b + m->n, t) < t) return 0;
            m->n += t;
        } else if (!go(m, m->pos + t)) return 0;
        if (z != 255) return 1;                         /* else it goes on in the next page */
    }
}

/* the last page start in the 64K before the end that carries a position */
static int64_t opus_length(Mc* m)
{
    uint8_t* b;
    uint32_t span = m->io.size < 65536 + 512 ? m->io.size : 65536 + 512;
    int64_t g = 0;
    int i, n;
    if (!span || !(b = av_malloc(span))) return 0;
    if (go(m, m->io.size - span)) {
        n = get(m, b, span);
        for (i = n - 27; i >= 0; i--)
            if (b[i] == 'O' && !memcmp(b + i, "OggS", 4) && l32(b + i + 14) == m->serial && l32(b + i + 10) != 0xFFFFFFFF) {
                g = (int64_t)((uint64_t)l32(b + i + 10) << 32 | l32(b + i + 6));
                break;
            }
    }
    av_free(b);
    return g;
}

/* 5.1 and others are several streams in one packet, and only the front three channels are heard: the others needn't be decoded.
   Makes a header of three channels, left, centre and right, with the streams that have them */
static void opus_front(Mc* m)
{
    uint8_t *b = m->b, *map = b + 21, to[3];
    int ch = b[9], streams, pairs, keep = 0, i, k;
    if (m->n < 21 + ch || b[18] != 1 || ch < 5 || ch > 8) return;     /* 4: no centre */
    streams = b[19];
    pairs = b[20];
    if (streams > 16 || pairs > streams) return;
    for (i = 0; i < ch; i++) if (map[i] != 255 && map[i] >= streams + pairs) return;
    for (i = 0; i < 3; i++) if (map[i] != 255) keep |= 1 << (map[i] < 2 * pairs ? map[i] / 2 : map[i] - pairs);
    if (!keep || keep == (1 << streams) - 1) return;
    b[19] = b[20] = 0;
    for (k = 0; k < streams; k++) if (keep >> k & 1) { b[19]++; b[20] += k < pairs; }
    for (i = 0; i < 3; i++) {
        int s = map[i] < 2 * pairs ? map[i] / 2 : map[i] - pairs, at = 0;
        for (k = 0; k < s && map[i] != 255; k++) at += keep >> k & 1;
        to[i] = map[i] == 255 ? 255 : s < pairs ? 2 * at + (map[i] & 1) : b[20] + at;
    }
    memcpy(map, to, 3);
    b[9] = m->ch = 3;
    m->n = 21 + 3;
    m->streams = streams;
    m->keep = keep;
}

static int opus_lace(const uint8_t* b, int n, int* at)     /* a length; -1: cut off */
{
    int v;
    if (*at >= n) return -1;
    if ((v = b[(*at)++]) < 252) return v;
    return *at < n ? v + 4 * b[(*at)++] : -1;
}
/* RFC 6716, appendix B: what one stream has of a packet, all but the last say their length. Returns the size, 0: damaged.
   from, to: the length that the last one doesn't have */
static int opus_part(const uint8_t* b, int n, int* from, int* to)
{
    int at = 1, code, count, vbr, sum = 0, len, i;
    if (n < 2) return 0;
    code = b[0] & 3;
    count = code ? 2 : 1;
    vbr = code == 2;
    if (code == 3) {
        count = b[1] & 63;
        vbr = b[1] >> 7;
        at = 2;
        if (!count) return 0;
        if (b[1] & 64) do {
            if (at >= n) return 0;
            i = b[at++];
            sum += i == 255 ? 254 : i;
        } while (i == 255);
    }
    if (vbr) for (i = 1; i < count; i++) {
        if ((len = opus_lace(b, n, &at)) < 0) return 0;
        sum += len;
    }
    *from = at;
    if ((len = opus_lace(b, n, &at)) < 0) return 0;
    *to = at;
    at += sum + (vbr ? len : len * count);
    return at <= n ? at : 0;
}
static int opus_cut(Mc* m)      /* the packet with the streams to keep: its new size, 0: damaged */
{
    uint8_t* b = m->b;
    int at = 0, to = 0, i;
    for (i = 0; i < m->streams; i++) {
        int from = 0, end = 0, size = i + 1 < m->streams ? opus_part(b + at, m->n - at, &from, &end) : m->n - at;
        if (size <= 0) return 0;
        if (m->keep >> i & 1) {
            if (!(m->keep >> (i + 1))) {                /* now the last one */
                memmove(b + to, b + at, from);
                memmove(b + to + from, b + at + end, size - end);
                return to + from + size - end;
            }
            memmove(b + to, b + at, size);
            to += size;
        }
        at += size;
    }
    return 0;
}

static int opus_open(Mc* m)     /* at the file's start */
{
    int64_t g;
    m->opus = 1;
    m->cap = 8192;
    if (!(m->b = av_malloc(m->cap + PAD)) || !packet(m, 1) || m->n < 19 || memcmp(m->b, "OpusHead", 8)) return 0;
    m->ch = m->b[9];
    m->rate = 48000;
    m->preskip = l16(m->b + 10);
    opus_front(m);
    if (!m->ch || m->ch > 8 || !open_dec(m, &ff_opus_decoder, m->b, m->n)) return 0;
    if (!packet(m, 0)) return 0;                        /* tags */
    while (m->si >= m->ns) {                            /* audio starts on a new page */
        int flags;
        m->data = m->pos;
        if (!page(m, &g, &flags)) return 0;
    }
    if (m->io.size) {
        g = opus_length(m) - m->preskip;
        if (g > 0) m->total = g;
    }
    m->skip = m->preskip;
    m->ns = m->si = 0;
    return go(m, m->data);
}

static int opus_next(Mc* m)
{
    m->off = m->avail = 0;
    if (!packet(m, 1)) return 0;
    if (m->n && m->keep) m->n = opus_cut(m);
    if (!m->n) return 1;
    memset(m->b + m->n, 0, PAD);
    feed(m, m->b, m->n);
    return 1;
}

/* ---- */
Mc* mc_open(const McIo* io)
{
    uint8_t h[10];
    int ok = 0;
    Mc* m = av_mallocz(sizeof(Mc));
    if (!m) return 0;
    m->io = *io;
    m->f = av_frame_alloc();
    m->p = av_packet_alloc();
    if (m->f && m->p && get(m, h, 10) == 10) {
        uint32_t at = 0;
        if (!memcmp(h, "ID3", 3)) {
            at = 10 + ((h[6] & 127) << 21 | (h[7] & 127) << 14 | (h[8] & 127) << 7 | (h[9] & 127)) + (h[5] & 16 ? 10 : 0);
            if (!go(m, at) || get(m, h, 4) < 4) h[0] = 0;
        }
        if (!memcmp(h, "fLaC", 4)) ok = go(m, at + 4) && flac_open(m);
        else if (!memcmp(h, "OggS", 4)) ok = go(m, at) && opus_open(m);
    }
    if (!ok) { mc_close(m); m = 0; }
    return m;
}

int mc_rate(const Mc* m) { return m->rate; }

static int clip16(int v) { return v > 32767 ? 32767 : v < -32768 ? -32768 : v; }
static inline int round16(float v)
{
    v *= 32768.0f;
    return v >= 32767.0f ? 32767 : v > -32768.0f ? (int)(v < 0 ? v - 0.5f : v + 0.5f) : -32768;     /* nan too */
}
static int sample(const AVFrame* f, int ch, int i)
{
    int planar = f->format >= AV_SAMPLE_FMT_U8P, k = planar ? i : i * f->ch_layout.nb_channels + ch;
    const uint8_t* p = f->extended_data[planar ? ch : 0];
    switch (planar ? f->format - AV_SAMPLE_FMT_U8P + AV_SAMPLE_FMT_U8 : f->format) {
    case AV_SAMPLE_FMT_S16: return ((const int16_t*)p)[k];
    case AV_SAMPLE_FMT_S32: return clip16((int)(((int64_t)((const int32_t*)p)[k] + 0x8000) >> 16));
    case AV_SAMPLE_FMT_FLT: return round16(((const float*)p)[k]);
    }
    return 0;
}

int mc_read(Mc* m, short* to, int frames)
{
    int done = 0;
    while (done < frames) {
        int n, i, ch;
        if (!m->avail) {
            if ((m->total && m->cur >= m->total) || !(m->opus ? opus_next(m) : flac_next(m))) break;
            continue;
        }
        n = m->avail < frames - done ? m->avail : frames - done;
        ch = m->f->ch_layout.nb_channels;
        i = 0;
        if (ch == 2 && m->f->format == AV_SAMPLE_FMT_FLTP) {        /* Opus */
            const float *a = (const float*)m->f->extended_data[0] + m->off, *b = (const float*)m->f->extended_data[1] + m->off;
            for (; i < n; i++, to += 2) { to[0] = (short)round16(a[i]); to[1] = (short)round16(b[i]); }
        } else if (ch == 2 && m->f->format == AV_SAMPLE_FMT_S16P) { /* 16 bit FLAC */
            const int16_t *a = (const int16_t*)m->f->extended_data[0] + m->off, *b = (const int16_t*)m->f->extended_data[1] + m->off;
            for (; i < n; i++, to += 2) { to[0] = a[i]; to[1] = b[i]; }
        }
        for (; i < n; i++) {
            int l = sample(m->f, 0, m->off + i), r = ch > 1 ? sample(m->f, 1, m->off + i) : l;
            if (ch > 2) {       /* front pair and centre at -3 dB */
                int c = sample(m->f, 2, m->off + i) * 181 / 256;
                l = clip16(l + c);
                r = clip16(r + c);
            }
            *to++ = (short)l;
            *to++ = (short)r;
        }
        m->off += n;
        m->avail -= n;
        m->cur += n;
        done += n;
    }
    return done;
}

void mc_close(Mc* m)
{
    if (!m) return;
    avcodec_free_context(&m->c);
    av_frame_free(&m->f);
    av_packet_free(&m->p);
    av_free(m->b);
    av_free(m);
}
