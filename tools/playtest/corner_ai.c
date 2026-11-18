/* corner_ai.c - AI-taken corner header duels (D-053, D-058): the same setup as corner_duel.c with no seats.
 * WP_SEEDS=N corners (default 30); arg "t" prints each corner. Everyone but the taker is nudged +-0.5 m at the kick. Counts the first touch after the kick (attackers /
 * defenders; of the attackers' touches, headers), the attackers' header shots on target / saved, goals.
 * Build: gcc -std=c17 -O2 -fwrapv -Isrc -Itests tools/playtest/corner_ai.c build/libwp_sim.a -o /tmp/corner_ai */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "sim/sim.h"
#include "sim/sim_internal.h"
#include "sim/tuning.h"
static SimState s;
static double d(fx v){return v/65536.0;}
int main(int argc,char**argv){
  int att=0,deff=0,none=0,goals=0,n=0,heads=0,saved=0,ontgt=0,tr=argc>1,ns=getenv("WP_SEEDS")?atoi(getenv("WP_SEEDS")):30;
  for(int seed=0;seed<ns;seed++){
    WpMatchConfig c=sim_config_7v7(); c.seed=(uint32_t)(seed+1); sim_init(&s,&c);
    for(int k=0;k<WP_MAX_SEATS;k++) s.seat_player[k]=-1;
    s.ball.pos=fv2_make(s.pitch.length/2-FX(1.0),(seed&1)?-FX(8.0):FX(8.0)); s.ball.vel=fv2_make(FX(5.0),0); s.ball.owner=-1; s.ball.last_touch=(int8_t)(s.n_per_side+2);
    WpInput in; memset(&in,0,sizeof in);
    int t; for(t=0;t<2000 && !(s.restart_kind==WP_RS_CORNER && s.restart_taker>=0);t++) sim_step(&s,&in);
    int tk=s.restart_taker;
    for(;t<3000 && s.restart_kind==WP_RS_CORNER;t++) sim_step(&s,&in);
    { WpRng hr; wp_rng_seed(&hr,(uint64_t)(1000+seed),7);   /* harness-only: jitter everyone but the taker at the kick */
      for(int i=0;i<2*s.n_per_side;i++){ if(i==tk) continue; fx dx=(fx)wp_rng_range(&hr,(uint32_t)FX(1.0))-FX(0.5); fx dy=(fx)wp_rng_range(&hr,(uint32_t)FX(1.0))-FX(0.5); s.players[i].pos=fv2_add(s.players[i].pos,fv2_make(dx,dy)); } }
    int first=-1,sc0=s.score[0],hk=0,fk=0; double fz=0; fv2 fp={0,0};
    for(int k=0;k<240;k++){ sim_step(&s,&in);
      if(first<0 && s.ball.last_touch>=0 && s.ball.last_touch!=tk){ first=s.ball.last_touch; fk=k; fz=d(s.ball.z); fp=s.players[first].pos;
        if(s.players[first].team==0 && s.players[first].last_touch_kind==WP_LT_HEADER){ heads++; hk=1; } }
      else if(hk==1 && s.ball.last_touch!=first){ hk=2; if(s.players[s.ball.last_touch].role==WP_ROLE_KEEPER) saved++; }
      if(hk==1 && fx_abs(s.ball.pos.x)>s.pitch.length/2){ hk=2; if(fx_abs(s.ball.pos.y)<s.pitch.goal_width/2 && s.ball.z<s.pitch.goal_height) ontgt++; } }
    n++; if(first<0) none++; else if(s.players[first].team==0) att++; else deff++;
    goals+=s.score[0]>sc0;
    if(tr) printf("seed %d: first p%d (team %d) k%d at (%.1f,%.1f) z %.2f kind %d goal %d\n",seed,first,first>=0?s.players[first].team:-1,fk,d(fp.x),d(fp.y),fz,first>=0?s.players[first].last_touch_kind:-1,s.score[0]>sc0);
  }
  printf("AI corners %d: first touch attackers %d (headers %d) defenders %d nobody %d goals %d | headers: keeper touched %d, on target past him %d\n",n,att,heads,deff,none,goals,saved,ontgt);
}
