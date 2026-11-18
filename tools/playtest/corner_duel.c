/* corner_duel.c - corner header duels (D-053, D-058). args: mode skip holdmin holdmax [trace]; mode 0 = no button,
 * 1 = SHOOT pressed 18-22 ticks after the kick (buffered header), 2 = pressed late (70-74), 3 = WP_PRESS=k (k..k+3).
 * skip: 0 = wait for the walk-up, 1 = a PASS press skips it (then 20 ticks, then the A hold), 2 = A held from the
 * setup tick (skips the walk-up and fills the meter: how it's played, test_corner #4/#5). WP_SEEDS=N (default 6); every player but the taker is nudged up to +-0.5 m at the kick (WP_JITTER=cm, full width).
 * Counts the first touch after the kick (attackers / defenders), the attackers' headers, goals. Build: gcc -std=c17 -O2 -fwrapv -Isrc -Itests tools/playtest/corner_duel.c build/libwp_sim.a -o /tmp/corner_duel */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include "sim/sim.h"
#include "sim/sim_internal.h"
#include "sim/tuning.h"
#include "sim/contact_internal.h"
static SimState s;
static double d(fx v){return v/65536.0;}
static void step(WpSeatInput in){WpInput a;memset(&a,0,sizeof a);a.seat[0]=in;sim_step(&s,&a);}
static fx JIT=FX(1.0);
static double mark_d=0;
static int kinds[WP_LT_N];   /* WP_JITTER=cm: players nudged +-JIT/2 at the kick (default 100 cm: +-0.5 m) */
int main(int argc,char**argv){
  if(getenv("WP_JITTER")) JIT=(fx)(atoi(getenv("WP_JITTER"))*655);
  int mode=atoi(argv[1]), skip=atoi(argv[2]), H0=atoi(argv[3]), H1=atoi(argv[4]), tr=argc>5;
  int PR=getenv("WP_PRESS")?atoi(getenv("WP_PRESS")):40;
  int att=0,deff=0,none=0,goals=0,n=0,heads=0,runner=0,saved=0,ontgt=0,ns=getenv("WP_SEEDS")?atoi(getenv("WP_SEEDS")):6;
  for(int seed=0;seed<ns;seed++) for(int hold=H0;hold<=H1;hold+=8){
    WpMatchConfig c=sim_config_7v7(); c.seed=(uint32_t)(seed+1); sim_init(&s,&c);
    s.ball.pos=fv2_make(s.pitch.length/2-FX(1.0),(seed&1)?-FX(8.0):FX(8.0)); s.ball.vel=fv2_make(FX(5.0),0); s.ball.owner=-1; s.ball.last_touch=(int8_t)(s.n_per_side+2);
    WpSeatInput no={0,0,0};
    int t; for(t=0;t<1500 && !(s.restart_kind==WP_RS_CORNER && s.restart_taker>=0);t++) step(no);
    fv2 ps=fv2_make(s.pitch.length/2-FX(9.0),0);
    fv2 u=fv2_norm(fv2_sub(ps,s.restart_spot));
    WpSeatInput in={(int8_t)(u.x*127/65536),(int8_t)(u.y*127/65536),0};
    int me;
    if(skip==2){ me=s.seat_player[0]; in.buttons=WP_BTN_LOB; for(int k=0;k<hold;k++) step(in); }   /* A at once: skips + meter */
    else {
    if(skip){ step(no); WpSeatInput sk=in; sk.buttons=WP_BTN_PASS; step(sk); step(in); }
    for(;t<2000 && !(s.phase==WP_PHASE_PLAY && s.ball.owner==s.restart_taker);t++) step(in);
    me=s.seat_player[0];
    for(int k=0;k<20;k++) step(in);
    in.buttons=WP_BTN_LOB; for(int k=0;k<hold;k++) step(in);
    }
    in.buttons=0; step(in);
    int to=s.players[me].kick.to-1;
    { WpRng hr; wp_rng_seed(&hr,(uint64_t)(1000+seed*16+hold),7);   /* harness-only: jitter everyone but the taker */
      for(int i=0;i<2*s.n_per_side;i++){ if(i==me) continue; fx dx=(fx)wp_rng_range(&hr,(uint32_t)JIT)-JIT/2; fx dy=(fx)wp_rng_range(&hr,(uint32_t)JIT)-JIT/2; s.players[i].pos=fv2_add(s.players[i].pos,fv2_make(dx,dy)); } }
    runner += to>=0 && s.players[to].pos.x > s.pitch.length/2-FX(13.0) && fx_abs(s.players[to].pos.y) < FX(12.0);   /* in the box */
    if(to>=0){ fx bd=FX(99.0); for(int j=s.n_per_side;j<2*s.n_per_side;j++){ if(s.players[j].role==WP_ROLE_KEEPER) continue; fx dd=fv2_len(fv2_sub(s.players[j].pos,s.players[to].pos)); if(dd<bd) bd=dd; } mark_d+=d(bd); }
    int first=-1,sc0=s.score[0],hk=0; fv2 fp={0,0}; double fz=0;
    for(int k=0;k<240;k++){ WpSeatInput q={0,0,0}; if((mode==1&&k>=18&&k<22)||(mode==2&&k>=70&&k<74)||(mode==3&&k>=PR&&k<PR+4)) q.buttons=WP_BTN_SHOOT; step(q);
      if(tr && k%10==0 && first<0){ AirChoice ac; int ok=to>=0?aerial_choose(&s,to,&ac):0; printf("   ac ok %d act %d head %d to (%.1f,%.1f) t %d z %.1f sp %.1f | ",ok,ok?ac.act:0,ok?ac.head:0,ok?d(ac.to.x):0,ok?d(ac.to.y):0,ok?ac.t:0,ok?d(ac.z):0,ok?d(ac.speed):0);} if(tr && k%10==0 && first<0) printf("   k%3d ball (%.1f,%.1f,%.1f) rcv (%.1f,%.1f) seat %d\n",k,d(s.ball.pos.x),d(s.ball.pos.y),d(s.ball.z),to>=0?d(s.players[to].pos.x):0,to>=0?d(s.players[to].pos.y):0,s.seat_player[0]);
      if(first<0 && s.ball.last_touch>=0 && s.ball.last_touch!=me){first=s.ball.last_touch; fp=s.players[first].pos; fz=d(s.ball.z); if(s.players[first].team==0) kinds[s.players[first].last_touch_kind]++; if(s.players[first].team==0 && s.players[first].last_touch_kind==WP_LT_HEADER){ heads++; hk=1; if(tr) printf("   header k%d at (%.1f,%.1f,z%.2f) vel (%.1f,%.1f,%.1f)\n",k,d(s.ball.pos.x),d(s.ball.pos.y),d(s.ball.z),d(s.ball.vel.x),d(s.ball.vel.y),d(s.ball.vz));} }
      if(hk==1 && s.ball.last_touch!=first){ hk=2; if(s.players[s.ball.last_touch].role==WP_ROLE_KEEPER) saved++; }
      if(hk==1 && fx_abs(s.ball.pos.x)>s.pitch.length/2){ hk=2; if(fx_abs(s.ball.pos.y)<s.pitch.goal_width/2 && s.ball.z<s.pitch.goal_height) ontgt++; } }
    if(tr) printf("hold %d to p%d first p%d at (%.1f,%.1f) z %.1f goal %d hk %d\n",hold,to,first,d(fp.x),d(fp.y),fz,s.score[0]>sc0,hk);
    n++; if(first<0) none++; else if(s.players[first].team==0) att++; else deff++;
    goals+=s.score[0]>sc0;
  }
  printf("holds %d-%d mode %d skip %d: corners %d attackers %d (headers %d) defenders %d nobody %d goals %d | to a box runner %d | headers: keeper touched %d, crossed the line on target %d | marker at the kick %.2f m\n",H0,H1,mode,skip,n,att,heads,deff,none,goals,runner,saved,ontgt,mark_d/n);
  printf("  attackers' first touches by kind (WP_LT_*):"); for(int k=0;k<WP_LT_N;k++) printf(" %d",kinds[k]); printf("\n");
}
