#include "score_store.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static uint8_t flash[12288];
static bool unavailable;
static unsigned busy, writes, erases;
static uint32_t now;
static bool rd(void *c,uint32_t a,uint8_t *p,size_t n){
    (void)c;assert(a+n<=sizeof(flash));if(unavailable)return false;memcpy(p,flash+a,n);return true;
}
static bool pg(void *c,uint32_t a,const uint8_t *p,size_t n){
    (void)c;assert(!busy && a+n<=sizeof(flash) && a/256==(a+n-1)/256);
    if(unavailable)return false;
    for(size_t i=0;i<n;++i){assert((flash[a+i]&p[i])==p[i]);flash[a+i]&=p[i];}
    ++writes;busy=3;return true;
}
static bool er(void *c,uint32_t a){
    (void)c;assert(!busy && a%4096==0 && a+4096<=sizeof(flash));
    if(unavailable)return false;
    memset(flash+a,255,4096);++erases;busy=40;return true;
}
static bool st(void *c,uint8_t *p){(void)c;if(unavailable)return false;*p=busy?1:0;if(busy)--busy;return true;}
static ScoreMedia media(void){return (ScoreMedia){0,rd,pg,er,st};}
static GameResult result(uint32_t n){return (GameResult){.number=n,.duration_ms=5010,.tolerance_mdeg=6000,.completed=1,.outcome=GAME_ABORTED,.reason=REASON_USER};}
static void drain(ScoreStore *s){for(unsigned i=0;s->queued && s->available && i<1000;++i)score_store_step(s,++now);assert(!s->queued);}
int main(void){
    ScoreStore s;ScoreHistory h;
    memset(flash,255,sizeof(flash));assert(score_store_open(&s,media(),&h) && h.count==0);
    assert(score_crc((const uint8_t *)"123456789",9)==0xcbf43926u);
    for(unsigned i=1;i<=500;++i){GameResult g=result(i);assert(score_store_submit(&s,&g));drain(&s);}
    assert(erases==4 && writes==1000);
    assert(score_store_open(&s,media(),&h) && h.count==32 && s.last_number==500);
    for(unsigned i=0;i<32;++i)assert(h.entries[i].number==469+i);
    uint8_t complete[32];score_encode(complete,&(GameResult){.number=501,.duration_ms=11060,.tolerance_mdeg=6000,.completed=3,.outcome=GAME_WON,.reason=REASON_COMPLETE});
    complete[28]=0xed;complete[29]=0x17;complete[30]=0x4d;complete[31]=0xc0;
    GameResult decoded;assert(score_decode(complete,&decoded));
    uint8_t baseline[12288];memcpy(baseline,flash,sizeof(flash));
    uint32_t cursor=s.cursor;
    for(unsigned cut=0;cut<32;++cut){
        memcpy(flash,baseline,sizeof(flash));memcpy(flash+cursor,complete,cut);
        assert(score_store_open(&s,media(),&h));assert(s.last_number==500 && h.count==32);
        GameResult g=result(501);assert(score_store_submit(&s,&g));drain(&s);
        assert(score_store_open(&s,media(),&h));assert(s.last_number==501 && h.entries[31].outcome==GAME_ABORTED);
    }
    for(unsigned byte=0;byte<32;++byte){
        uint8_t corrupt[32];memcpy(corrupt,complete,32);corrupt[byte]^=1;
        assert(!score_decode(corrupt,&decoded));
    }
    memcpy(flash,baseline,sizeof(flash));assert(score_store_open(&s,media(),&h));
    for(unsigned i=0;i<4;++i){GameResult g=result(501+i);assert(score_store_submit(&s,&g));}
    GameResult overflow=result(505);assert(!score_store_submit(&s,&overflow) && s.queue_lost==1);
    unavailable=true;assert(score_store_step(&s,++now) && !s.available);unavailable=false;busy=0;
    assert(score_store_open(&s,media(),&h) && s.last_number==500);
    puts("store: 500 results, sector rotation, last-32 order, 32 torn prefixes, 32 corrupt bytes, queue/fault recovery PASS");
    return 0;
}
