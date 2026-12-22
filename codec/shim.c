/* Variant C: just enough of libavutil/libavcodec/libswresample for the unmodified FLAC and Opus decoder objects.
   Prototype for size measurement; validated against variant A on the PC. */
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <stdarg.h>
#include "config.h"
#include "libavcodec/avcodec.h"
#include "libavcodec/codec_internal.h"
#include "libavutil/audio_fifo.h"
#include "libavutil/crc.h"
#include "libavutil/opt.h"
#include "libavutil/tx.h"
#include "libavutil/mem.h"
#include "libavutil/avassert.h"
#include "libswresample/swresample.h"
/* memory: 16 byte alignment is enough for scalar code */
void*av_malloc(size_t n){return malloc(n?n:1);}
void*av_mallocz(size_t n){return calloc(1,n?n:1);}
void*av_calloc(size_t a,size_t b){return b&&a>(size_t)-1/b?0:calloc(a?a:1,b?b:1);}
void*av_realloc(void*p,size_t n){return realloc(p,n);}
void av_free(void*p){free(p);}
void av_freep(void*a){void*p;memcpy(&p,a,sizeof p);memset(a,0,sizeof p);free(p);}
void av_fast_malloc(void*a,unsigned*z,size_t n){void*p;if(n<=*z)return;av_freep(a);p=malloc(n);memcpy(a,&p,sizeof p);*z=p?n:0;}
void av_log(void*a,int l,const char*f,...){}
void avpriv_request_sample(void*a,const char*f,...){}
const char*av_default_item_name(void*p){return "";}
int av_get_bytes_per_sample(enum AVSampleFormat f){static const uint8_t b[]={1,2,4,4,8,1,2,4,4,8};return (unsigned)f<10?b[f]:0;}
int av_sample_fmt_is_planar(enum AVSampleFormat f){return f>=AV_SAMPLE_FMT_U8P;}
int av_samples_get_buffer_size(int*ls,int nch,int n,enum AVSampleFormat f,int al){int b=av_get_bytes_per_sample(f),pl=av_sample_fmt_is_planar(f);if(!al){al=1;n=FFALIGN(n,32);}
  if(!b||n<=0||nch<=0||(int64_t)n*nch*b>INT32_MAX/2)return AVERROR(EINVAL);int l=pl?FFALIGN(n*b,al):FFALIGN(n*b*nch,al);if(ls)*ls=l;return pl?l*nch:l;}
int av_samples_fill_arrays(uint8_t**d,int*ls,const uint8_t*buf,int nch,int n,enum AVSampleFormat f,int al){int l,z=av_samples_get_buffer_size(&l,nch,n,f,al);if(z<0)return z;if(ls)*ls=l;d[0]=(uint8_t*)buf;if(av_sample_fmt_is_planar(f))for(int c=1;c<nch;c++)d[c]=buf?d[c-1]+l:0;return z;}
int av_channel_layout_copy(AVChannelLayout*d,const AVChannelLayout*s){*d=*s;return 0;}
void av_channel_layout_uninit(AVChannelLayout*l){memset(l,0,sizeof*l);}
int ff_get_buffer(AVCodecContext*a,AVFrame*f,int fl){int c=a->ch_layout.nb_channels,l,z=av_samples_get_buffer_size(&l,c,f->nb_samples,a->sample_fmt,32);
  if(z<0||c>8)return AVERROR(EINVAL);if(z>(int)(size_t)f->opaque){free(f->data[0]);f->opaque=0;if(!(f->data[0]=malloc(z)))return AVERROR(ENOMEM);f->opaque=(void*)(size_t)z;}
  f->format=a->sample_fmt;f->sample_rate=a->sample_rate;f->ch_layout=a->ch_layout;f->extended_data=f->data;return av_samples_fill_arrays(f->data,f->linesize,f->data[0],c,f->nb_samples,a->sample_fmt,32)<0?-1:0;}
int ff_thread_get_buffer(AVCodecContext*a,AVFrame*f,int fl){return ff_get_buffer(a,f,fl);}
/* CRC: FLAC header CRC-8 only; the demuxer already checks the CRC-16 */
static AVCRC crc8[256];
const AVCRC*av_crc_get_table(AVCRCId id){if(!crc8[1])for(int i=0;i<256;i++){unsigned c=i;for(int k=0;k<8;k++)c=c&0x80?c<<1^0x07:c<<1;crc8[i]=c&255;}return crc8;}
uint32_t av_crc(const AVCRC*t,uint32_t c,const uint8_t*b,size_t n){while(n--)c=t[(c^*b++)&255];return c;}
/* planar float fifo */
struct AVAudioFifo{int ch,n,cap;float*b[2];};
AVAudioFifo*av_audio_fifo_alloc(enum AVSampleFormat f,int ch,int n){AVAudioFifo*q=calloc(1,sizeof*q);if(!q)return 0;q->ch=ch;return q;}
void av_audio_fifo_free(AVAudioFifo*q){if(q){free(q->b[0]);free(q->b[1]);free(q);}}
int av_audio_fifo_size(AVAudioFifo*q){return q->n;}
void av_audio_fifo_reset(AVAudioFifo*q){q->n=0;}
int av_audio_fifo_write(AVAudioFifo*q,void*const*d,int n){if(n<=0)return 0;if(q->n+n>q->cap){int z=q->n+n+64;for(int c=0;c<q->ch;c++){float*p=realloc(q->b[c],z*4);if(!p)return AVERROR(ENOMEM);q->b[c]=p;}q->cap=z;}
  for(int c=0;c<q->ch;c++)memcpy(q->b[c]+q->n,d[c],n*4);q->n+=n;return n;}
int av_audio_fifo_read(AVAudioFifo*q,void*const*d,int n){if(n>q->n)n=q->n;if(n<=0)return 0;for(int c=0;c<q->ch;c++){memcpy(d[c],q->b[c],n*4);memmove(q->b[c],q->b[c]+n,(q->n-n)*4);}q->n-=n;return n;}
/* SILK resampler: 8/12/16 kHz to 48 kHz, integer ratio windowed sinc FIR, HALF taps each side */
enum{HALF=8,HIST=24};
struct SwrContext{int ch,rate,r,delay,half,open;float h[6][2*HALF];float hist[2][HIST];};
SwrContext*swr_alloc(void){SwrContext*s=calloc(1,sizeof*s);if(s)s->ch=2;return s;}
void swr_free(SwrContext**s){free(*s);*s=0;}
void swr_close(SwrContext*s){s->open=0;}
int swr_is_initialized(SwrContext*s){return s->open;}
int av_opt_set_int(void*o,const char*n,int64_t v,int f){SwrContext*s=o;if(!strcmp(n,"in_sample_rate"))s->rate=(int)v;return 0;}
int av_opt_get_int(void*o,const char*n,int f,int64_t*v){*v=((SwrContext*)o)->rate;return 0;}
int av_opt_set_chlayout(void*o,const char*n,const AVChannelLayout*l,int f){((SwrContext*)o)->ch=l->nb_channels;return 0;}
int swr_init(SwrContext*s){memset(s->hist,0,sizeof s->hist);s->r=48000/s->rate;s->open=1;return 0;}
int swr_convert(SwrContext*s,uint8_t*const*out,int no,const uint8_t*const*in,int ni){
  if(!out){ s->delay=ni; s->half=ni<HALF?ni:HALF;
    for(int p=0;p<s->r;p++){float sum=0;for(int k=0;k<2*s->half;k++){float x=(k-s->half+1)-(float)p/s->r,a=(float)M_PI*0.97f*x,w=x/s->half;w=1-w*w;s->h[p][k]=(fabsf(x)<1e-6f?1:sinf(a)/a)*(w>0?w*w:0);sum+=s->h[p][k];}for(int k=0;k<2*s->half;k++)s->h[p][k]/=sum;}
    return 0; }
  if(!in||ni<=0){for(int c=0;c<s->ch;c++)memset(out[c],0,no*4);return no;}
  for(int c=0;c<s->ch;c++){ const float*x=(const float*)in[c];float*y=(float*)out[c],t[2*HALF];
    for(int i=0;i<ni;i++){ int b=i-s->delay-s->half+1; for(int k=0;k<2*s->half;k++)t[k]=b+k<0?s->hist[c][HIST+b+k]:x[b+k];
      for(int p=0;p<s->r;p++){float a=0;for(int k=0;k<2*s->half;k++)a+=t[k]*s->h[p][k];y[i*s->r+p]=a;} }
    if(ni>=HIST)memcpy(s->hist[c],x+ni-HIST,HIST*4); }
  return ni*s->r; }
/* inverse MDCT of 15<<k coefficients through a DCT-IV and a radix 2/3/4/5 complex FFT */
typedef struct{float re,im;}cf;
struct AVTXContext{int l,n;float sc;cf*tw,*rot,*tmp;};
static inline cf mul(cf a,cf b){cf r={a.re*b.re-a.im*b.im,a.re*b.im+a.im*b.re};return r;}
/* n is 480, 240, 120 or 60: factors 5 and 3 first, then 4s, the last one 4 or 2 */
static void fft(const cf*in,cf*out,int n,int st,const cf*tw){
  if(n==4){
    cf a=in[0],b=in[st],c=in[2*st],d=in[3*st],p={a.re+c.re,a.im+c.im},q={a.re-c.re,a.im-c.im},s={b.re+d.re,b.im+d.im},t={b.re-d.re,b.im-d.im};
    out[0].re=p.re+s.re;out[0].im=p.im+s.im;out[2].re=p.re-s.re;out[2].im=p.im-s.im;out[1].re=q.re+t.im;out[1].im=q.im-t.re;out[3].re=q.re-t.im;out[3].im=q.im+t.re;return;}
  if(n==2){cf a=in[0],b=in[st];out[0].re=a.re+b.re;out[0].im=a.im+b.im;out[1].re=a.re-b.re;out[1].im=a.im-b.im;return;}
  if(n==1){*out=*in;return;}
  int r=n%5==0?5:n%3==0?3:4,m=n/r; for(int i=0;i<r;i++)fft(in+i*st,out+i*m,m,st*r,tw);
  const cf*w1=tw,*w2=tw,*w3=tw,*w4=tw; cf*o0=out,*o1=out+m,*o2=o1+m,*o3=o2+m,*o4=o3+m;
  if(r==4)for(int k=0;k<m;k++,w1+=st,w2+=2*st,w3+=3*st){ cf a=o0[k],b=mul(o1[k],*w1),c=mul(o2[k],*w2),d=mul(o3[k],*w3);
      cf p={a.re+c.re,a.im+c.im},q={a.re-c.re,a.im-c.im},s={b.re+d.re,b.im+d.im},t={b.re-d.re,b.im-d.im};
      o0[k].re=p.re+s.re;o0[k].im=p.im+s.im;o2[k].re=p.re-s.re;o2[k].im=p.im-s.im;o1[k].re=q.re+t.im;o1[k].im=q.im-t.re;o3[k].re=q.re-t.im;o3[k].im=q.im+t.re;}
  else if(r==3)for(int k=0;k<m;k++,w1+=st,w2+=2*st){ cf a=o0[k],b=mul(o1[k],*w1),c=mul(o2[k],*w2); const float h=0.866025403784f;
      cf s={b.re+c.re,b.im+c.im},d={(b.im-c.im)*h,(c.re-b.re)*h},t={a.re-0.5f*s.re,a.im-0.5f*s.im};
      o0[k].re=a.re+s.re;o0[k].im=a.im+s.im;o1[k].re=t.re+d.re;o1[k].im=t.im+d.im;o2[k].re=t.re-d.re;o2[k].im=t.im-d.im;}
  else for(int k=0;k<m;k++,w1+=st,w2+=2*st,w3+=3*st,w4+=4*st){ cf a=o0[k],b=mul(o1[k],*w1),c=mul(o2[k],*w2),d=mul(o3[k],*w3),e=mul(o4[k],*w4);
      const float c1=0.309016994375f,c2=-0.809016994375f,s1=0.951056516295f,s2=0.587785252292f;
      cf p={b.re+e.re,b.im+e.im},q={c.re+d.re,c.im+d.im},u={b.re-e.re,b.im-e.im},v={c.re-d.re,c.im-d.im};
      cf x={a.re+c1*p.re+c2*q.re,a.im+c1*p.im+c2*q.im},y={a.re+c2*p.re+c1*q.re,a.im+c2*p.im+c1*q.im},g={s1*u.im+s2*v.im,-(s1*u.re+s2*v.re)},h={s2*u.im-s1*v.im,-(s2*u.re-s1*v.re)};
      o0[k].re=a.re+p.re+q.re;o0[k].im=a.im+p.im+q.im;o1[k].re=x.re+g.re;o1[k].im=x.im+g.im;o4[k].re=x.re-g.re;o4[k].im=x.im-g.im;o2[k].re=y.re+h.re;o2[k].im=y.im+h.im;o3[k].re=y.re-h.re;o3[k].im=y.im-h.im;} }
static void imdct(AVTXContext*s,void*out,void*in,ptrdiff_t st){ const float*x=in;float*y=out;int l=s->l,n=s->n;cf*t=s->tmp,*u=t+n;st/=4;
  for(int k=0;k<n;k++){cf a={x[2*k*st],x[(l-1-2*k)*st]};t[k]=mul(a,s->rot[k]);}
  fft(t,u,n,1,s->tw);
  for(int k=0;k<n;k++){cf a=mul(u[k],s->rot[k]);y[l-1-2*k]=a.re*s->sc;y[2*k]=-a.im*s->sc;} }
void av_tx_uninit(AVTXContext**s){if(*s){free((*s)->tw);free(*s);*s=0;}}
int av_tx_init(AVTXContext**c,av_tx_fn*fn,enum AVTXType t,int inv,int len,const void*sc,uint64_t fl){AVTXContext*s=calloc(1,sizeof*s);int n=len/2;if(!s)return AVERROR(ENOMEM);*c=s;
  if(!(s->tw=malloc(4*n*sizeof(cf))))return AVERROR(ENOMEM);s->rot=s->tw+n;s->tmp=s->rot+n;s->l=len;s->n=n;s->sc=*(const float*)sc;
  for(int k=0;k<n;k++){float a=-2*(float)M_PI*k/n,b=-(float)M_PI*(8*k+1)/(8*len);s->tw[k].re=cosf(a);s->tw[k].im=sinf(a);s->rot[k].re=cosf(b);s->rot[k].im=sinf(b);}
  *fn=imdct;return 0;}
/* the libavcodec calls mc.c uses */
AVCodecContext*avcodec_alloc_context3(const AVCodec*c){return calloc(1,sizeof(AVCodecContext));}
int avcodec_open2(AVCodecContext*a,const AVCodec*c,AVDictionary**o){const FFCodec*f=ffcodec(c);a->codec=c;a->codec_id=c->id;if(!(a->priv_data=calloc(1,f->priv_data_size)))return AVERROR(ENOMEM);
  *(const AVClass**)a->priv_data=c->priv_class;
  for(const AVOption*p=c->priv_class->option;p->name;p++)*(int*)((char*)a->priv_data+p->offset)=(int)p->default_val.i64;return f->init(a);}
void avcodec_free_context(AVCodecContext**p){AVCodecContext*a=*p;if(!a)return;if(a->priv_data){ffcodec(a->codec)->close(a);free(a->priv_data);}free(a->extradata);free(a);*p=0;}
void avcodec_flush_buffers(AVCodecContext*a){if(ffcodec(a->codec)->flush)ffcodec(a->codec)->flush(a);}
AVPacket*av_packet_alloc(void){return calloc(1,sizeof(AVPacket));}
void av_packet_free(AVPacket**p){free(*p);*p=0;}
AVFrame*av_frame_alloc(void){return calloc(1,sizeof(AVFrame));}
void av_frame_free(AVFrame**f){if(*f){free((*f)->data[0]);free(*f);*f=0;}}
static AVPacket*pend; static int skip,flushed;
int avcodec_send_packet(AVCodecContext*a,const AVPacket*p){pend=(AVPacket*)p;flushed=!p;return 0;}
int avcodec_receive_frame(AVCodecContext*a,AVFrame*f){int got=0,r;AVPacket z;if(!pend){return -1;}z=*pend;pend=0;r=ffcodec(a->codec)->cb.decode(a,f,&got,&z);return r<0||!got?-1:0;}
