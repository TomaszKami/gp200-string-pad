/* String Pad: the guitar is only analysed. A resonator bank finds the sounding
 * notes and a built-in string machine plays them.
 * Mode 0: chord + bass, pitch classes revoiced in a fixed register.
 * Mode 1: the detected pitches themselves.
 * With "FS Freeze" = 1 the block footswitch holds the chord instead of bypassing. */
#include "fx.h"
#include "notes.h"

#define BANK 49        /* MIDI 40..88 */
#define VOICES 10
#define LINES 8
#define LN 8192u
#define EN 2048u
#define FRAME 128u     /* analysis period in decimated samples (11.6 ms) */

typedef struct { float env, ph[2], step; int note, want, fast; } Voice;
typedef struct {
    float z[4], re[BANK], im[BANK];
    unsigned dec, count, w, ew, tick;
    unsigned char score[BANK], on[BANK];
    Voice v[VOICES];
    float lp1, lp2, hp, lfoa, lfob, del[3], inc[3];
    float rlp[LINES];
    float ens[EN];
} State;
FX_STATE(State);

FX_INIT {
    fx_zero(s,sizeof(*s));
    fx_zero(owner_history(),LINES*LN*sizeof(float));
    for(unsigned i=0;i<VOICES;i++){
        s->v[i].ph[0]=(float)i*.097f;
        s->v[i].ph[1]=(float)i*.061f+.37f;
    }
}

static inline float biquad(float x,const float *c,float *z){
    float y=c[0]*x+z[0];
    z[0]=c[1]*x-c[3]*y+z[1];
    z[1]=c[2]*x-c[4]*y;
    return y;
}

/* pick the fundamentals out of the resonator amplitudes */
static void analyse(State *s,float floor){
    float m[BANK], left[BANK], top=0.f;
    for(int n=0;n<BANK;n++){
        float a=__builtin_fabsf(s->re[n]), b=__builtin_fabsf(s->im[n]);
        float mag=(a>b ? a+.4f*b : b+.4f*a)*RES_N[n];
        m[n]=left[n]=mag;
        if(mag>top) top=mag;
    }
    float limit=top*.16f>floor ? top*.16f : floor;
    int found=0;
    for(int n=0;n<BANK;n++){
        int hit=0;
        if(found<6 && left[n]>limit && (n==0 || m[n]>=m[n-1]) && (n==BANK-1 || m[n]>m[n+1])){
            static const unsigned char up[5]={12,19,24,28,31};
            static const float share[5]={.9f,.7f,.5f,.4f,.3f};
            hit=1; found++;
            for(int h=0;h<5;h++) if(n+up[h]<BANK) left[n+up[h]]-=share[h]*m[n];
        }
        if(hit){ if(s->score[n]<14) s->score[n]++; }
        else if(s->score[n]) s->score[n]--;
        if(s->score[n]>=7) s->on[n]=1;
        else if(!s->score[n]) s->on[n]=0;
    }
}

/* turn the held notes into voice assignments */
static void arrange(State *s,int exact,int shift,int silent){
    int want[VOICES], count=0;
    if(!silent){
        if(exact){
            for(int n=0;n<BANK && count<8;n++) if(s->on[n]) want[count++]=40+n+shift;
        }else{
            unsigned classes=0; int bass=-1;
            for(int n=0;n<BANK;n++) if(s->on[n]){
                if(bass<0) bass=40+n;
                classes|=1u<<((40+n)%12);
            }
            if(bass>=0) want[count++]=40+(bass-40)%12+shift;
            for(int k=0;k<12 && count<8;k++)
                if(classes&(1u<<((55+k)%12))) want[count++]=55+k+shift;
        }
    }
    for(int i=0;i<VOICES;i++){s->v[i].want=0;s->v[i].fast=0;}
    for(int k=0;k<count;k++){
        int at=-1;
        for(int i=0;i<VOICES;i++) if(s->v[i].note==want[k] && !s->v[i].want){at=i;break;}
        if(at>=0){s->v[at].want=1;want[k]=0;}
    }
    for(int k=0;k<count;k++){
        if(!want[k]) continue;
        int at=-1; float low=2.f;
        for(int i=0;i<VOICES;i++) if(!s->v[i].want && s->v[i].env<low){low=s->v[i].env;at=i;}
        if(at<0) break;
        if(low<=.002f){
            s->v[at].note=want[k]; s->v[at].want=1;
            s->v[at].step=STEP[want[k]-28];
        }else s->v[at].fast=1;     /* free it quickly, take it next time */
    }
}

static inline float blep_saw(float *ph,float dt){
    float t=*ph+dt;
    if(t>=1.f) t-=1.f;
    *ph=t;
    float y=2.f*t-1.f;
    if(t<dt){float x=t/dt; y-=x+x-x*x-1.f;}
    else if(t>1.f-dt){float x=(t-1.f)/dt; y-=x*x+x+x+1.f;}
    return y;
}

static inline float limiter(float x){
    float c=fx_clip(x,-1.5f,1.5f);
    return c-c*c*c*(4.f/27.f);
}

FX_AUDIO {
    static const unsigned short len[LINES]={1423,1777,2137,2503,2903,3331,3761,4219};
    float *hist=owner_history();
    int enabled_now=!FX_BYPASS;
    int fsmode=p[9]>=.5f;
    int on=enabled_now || fsmode;
    int freeze=p[8]>=.5f || (fsmode && enabled_now);
    int exact=p[0]>=.5f;
    int shift=p[5]>=.5f ? 12 : p[5]<=-.5f ? -12 : 0;
    float fin=fx_pct(p[1]), fout=fx_pct(p[2]), tone=fx_pct(p[3]);
    float rise=1.f/(FX_RATE*(.05f+2.95f*fin*fin));
    float fall=1.f/(FX_RATE*(.15f+5.85f*fout*fout));
    float cut=.035f+.45f*tone*tone;
    float ensemble=fx_pct(p[4]), room=fx_pct(p[6]), mix=fx_pct(p[7]);
    /* balance: 0..50 brings the synth up under an untouched guitar,
     * 50..100 keeps the synth at full and fades the guitar out */
    float dry=fx_clip(2.f-2.f*mix,0.f,1.f), syn=fx_clip(2.f*mix,0.f,1.f);
    float quiet=1.f-fx_pct(p[10]);
    float floor=.0006f+.012f*quiet*quiet;

    for(unsigned n=0;n<frames;n++){
        float x=on ? .5f*(lr[2*n]+lr[2*n+1]) : 0.f;
        float low=biquad(biquad(x,BQ,&s->z[0]),BQ+5,&s->z[2]);
        if(!(s->dec=(s->dec+1u)&3u)){
            for(int k=0;k<BANK;k++){
                float re=s->re[k], im=s->im[k];
                s->re[k]=RES_C[k]*re-RES_S[k]*im+low;
                s->im[k]=RES_S[k]*re+RES_C[k]*im;
            }
            if(++s->count==FRAME){
                s->count=0;
                analyse(s,floor);
                if(!freeze || !on) arrange(s,exact,shift,!on);
            }
        }

        float synth=0.f;
        for(int i=0;i<VOICES;i++){
            Voice *v=&s->v[i];
            if(v->want) v->env=fx_clip(v->env+rise,0.f,1.f);
            else v->env=fx_clip(v->env-(v->fast ? 1.f/2205.f : fall),0.f,1.f);
            float a=blep_saw(&v->ph[0],v->step*1.0035f);
            float b=blep_saw(&v->ph[1],v->step*.9965f);
            synth+=(a+b)*v->env*v->env;
        }
        synth*=.085f;
        float y=fx_pole(synth,&s->lp1,cut);
        y=fx_pole(y,&s->lp2,cut);
        s->hp+=.008f*(y-s->hp);
        y-=s->hp;

        /* ensemble: three delay taps swept by a slow and a fast LFO, 120 degrees apart */
        if(!s->tick){
            s->lfoa+=.63f*(32.f/FX_RATE); if(s->lfoa>=1.f) s->lfoa-=1.f;
            s->lfob+=5.7f*(32.f/FX_RATE); if(s->lfob>=1.f) s->lfob-=1.f;
            for(int k=0;k<3;k++){
                float pa=s->lfoa+(float)k*(1.f/3.f), pb=s->lfob+(float)k*(1.f/3.f);
                if(pa>=1.f) pa-=1.f;
                if(pb>=1.f) pb-=1.f;
                float a=2.f*fx_tri(pa)-1.f, b=2.f*fx_tri(pb)-1.f;
                float target=330.f+150.f*a*(1.5f-.5f*a*a)+14.f*b*(1.5f-.5f*b*b);
                if(s->del[k]==0.f) s->del[k]=target;
                s->inc[k]=(target-s->del[k])*(1.f/32.f);
            }
        }
        s->tick=(s->tick+1u)&31u;
        s->ens[s->ew]=y;
        float t[3];
        for(int k=0;k<3;k++){
            s->del[k]+=s->inc[k];
            unsigned di=(unsigned)s->del[k];
            float f=s->del[k]-(float)di;
            float y0=s->ens[(s->ew-di)&(EN-1u)], y1=s->ens[(s->ew-di-1u)&(EN-1u)];
            t[k]=y0+f*(y1-y0);
        }
        s->ew=(s->ew+1u)&(EN-1u);
        float wl=fx_mix(y,(t[0]+t[1])*.7f,ensemble);
        float wr=fx_mix(y,(t[2]+t[1])*.7f,ensemble);

        /* small FDN hall, about 4 s */
        float d[LINES];
        for(int k=0;k<LINES;k++)
            d[k]=fx_pole(hist[(unsigned)k*LN+((s->w-len[k])&(LN-1u))],&s->rlp[k],.45f);
        float hl=.5f*(d[0]-d[2]+d[4]-d[6]), hr=.5f*(d[1]-d[3]+d[5]-d[7]);
        for(int step=1;step<LINES;step<<=1)
            for(int k=0;k<LINES;k++)
                if(!(k&step)){float a=d[k],b=d[k+step]; d[k]=a+b; d[k+step]=a-b;}
        for(int k=0;k<LINES;k++)
            hist[(unsigned)k*LN+s->w]=d[k]*(.35355339f*.86f)+(k&1 ? wr : wl)*.25f;
        s->w=(s->w+1u)&(LN-1u);

        if(on){
            lr[2*n]=dry*lr[2*n]+syn*limiter(wl+hl*room*1.6f);
            lr[2*n+1]=dry*lr[2*n+1]+syn*limiter(wr+hr*room*1.6f);
        }
    }
}
