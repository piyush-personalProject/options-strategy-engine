#include "engine.hpp"
#include <cassert>
#include <cmath>
#include <iostream>
using namespace ore;
static OptionQuote call(double k,double bid,double ask,double d){ return {OptionType::Call,45,k,bid,ask,d,0.018,0.18,-0.10,0.42,5000,20000}; }
static OptionQuote put(double k,double bid,double ask,double d){ return {OptionType::Put,45,k,bid,ask,d,0.018,0.18,-0.10,0.42,5000,20000}; }
int main(){
    int checks=0; auto ok=[&](bool x){ assert(x); checks++; };
    std::vector<OptionQuote> chain={call(170,12.8,13.0,.68),call(180,6.8,7.0,.52),call(190,3.0,3.2,.34),call(200,1.1,1.25,.18),
                                    put(170,2.8,3.0,-.30),put(180,6.5,6.7,-.48),put(190,12.5,12.8,-.66)};
    Request bull{"NVDA",180,View::Bullish,30,198,1000,80,Risk::Balanced};
    auto recs=recommend(bull,chain);
    ok(!recs.empty()); ok(recs[0].contracts>=1); ok(recs[0].contracts*recs[0].maxLoss<=1000.01);
    ok(recs[0].score>=recs.back().score);
    auto again=recommend(bull,chain);
    ok(again[0].strategy==recs[0].strategy && std::abs(again[0].score-recs[0].score)<1e-9); // no hidden state
    Request bear=bull; bear.view=View::Bearish; bear.target=162;
    auto bears=recommend(bear,chain); ok(!bears.empty() && bears[0].delta<0);
    Request big=bull; big.view=View::BigMove;
    auto bigs=recommend(big,chain); ok(!bigs.empty() && bigs[0].gamma>0);
    auto illiquid=chain; for(auto& q:illiquid){ q.volume=1; q.openInterest=1; }
    ok(recommend(bull,illiquid).empty());
    auto noGreeks=chain; for(auto& q:noGreeks){ q.delta=q.gamma=q.vega=q.theta=0; }
    auto enriched=recommend(bull,noGreeks); ok(!enriched.empty() && enriched[0].delta>0 && enriched[0].gamma>0 && enriched[0].theta<0);
    // Premarket: volume 0 but deep OI still tradable.
    auto premarket=chain; for(auto& q:premarket) q.volume=0;
    ok(!recommend(bull,premarket).empty());
    // Target profit matches expiry payoff; scenarios bracket spot.
    ok(std::abs(recs[0].targetProfit-expiryPayoff(recs[0],bull.target))<1e-6);
    ok(recs[0].scenarios.size()==5 && recs[0].scenarios[2].spot==bull.spot);
    // Risk changes desired delta, so scores must move.
    Request cons=bull; cons.risk=Risk::Conservative;
    Request aggr=bull; aggr.risk=Risk::Aggressive;
    ok(std::abs(recommend(cons,chain)[0].score-recommend(aggr,chain)[0].score)>1e-9);
    // Range view: iron condor is short gamma and still recommended.
    Request range=bull; range.view=View::Range; range.target=bull.spot;
    auto wide=chain; wide.push_back(put(160,0.8,1.0,-.15)); wide.push_back(put(175,3.9,4.1,-.38));
    wide.push_back(call(185,3.9,4.1,.42)); wide[7].gamma=0.008; wide[8].gamma=0.020; wide[9].gamma=0.020; // inner strikes nearer spot: higher gamma
    auto condors=recommend(range,wide);
    ok(!condors.empty() && condors[0].gamma<0);
    // Auto mode: ticker data decides view, no user view/target/IV input.
    AutoDecision upDecision; SignalMetrics up{0.03,0.12,0.04,0.06,62,0.35,1.2,true};
    auto autoBull=autoRecommend(bull,up,chain,upDecision);
    ok(upDecision.view==View::Bullish && upDecision.target>bull.spot && !autoBull.empty());
    AutoDecision downDecision; SignalMetrics down{-0.03,-0.12,-0.04,-0.06,38,0.35,1.2,true};
    auto autoBear=autoRecommend(bull,down,chain,downDecision);
    ok(downDecision.view==View::Bearish && downDecision.target<bull.spot && !autoBear.empty() && autoBear[0].delta<0);
    ok(recs[0].hedgeShares==-static_cast<int>(std::llround(recs[0].delta*recs[0].contracts)) && std::abs(recs[0].residualDelta)<=0.5 && recs[0].hedgeNotional==std::abs(recs[0].hedgeShares)*bull.spot);
    ok(recs[0].rebalanceBandShares>=10 && std::abs(recs[0].deltaDrift1Pct-recs[0].gamma*recs[0].contracts*bull.spot*0.01)<1e-9);
    ok(!recs[0].vegaRegime.empty() && !recs[0].thetaRegime.empty() && recs[0].totalVega==recs[0].vega*recs[0].contracts && recs[0].totalTheta==recs[0].theta*recs[0].contracts);
    auto sims=recommend(bull,chain,3,{180,185,178,190,182,195,188,200});
    ok(!sims.empty() && sims[0].hedgeSimulations.size()==3 && sims[0].hedgeSimulations[0].trades>=sims[0].hedgeSimulations[2].trades && sims[0].hedgeSimulations[1].hedgeCost>=0);
    auto advice=hedgeAdvisor({100,420,18,950,-310},{100,700,250,5});
    ok(advice.size()==3 && advice[0].quantity==420 && advice[0].after.delta==0);
    auto calm=hedgeAdvisor({100,20,1,100,-20},{100,700,250,5});
    ok(calm.size()==1 && calm[0].action=="Do nothing");
    AutoDecision calmDecision; SignalMetrics calmSignal{0,0,0,0,50,0.15,1.0,true};
    autoRecommend(bull,calmSignal,chain,calmDecision);
    ok(upDecision.activityScore>calmDecision.activityScore && upDecision.activityScore<=100);
    ok(!recs.empty() && recs[0].exactStrategy.find("defined-risk")!=std::string::npos);
    ok(upDecision.directionReturn20!=0 && upDecision.activityDirection>0);
    std::cout<<checks<<"/"<<checks<<" checks passed\n";
}
