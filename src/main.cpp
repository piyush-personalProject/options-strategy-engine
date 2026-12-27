#include "engine.hpp"
#include <iostream>
#include <sstream>
#include <string>
#include <cmath>
using namespace ore;
static std::string esc(std::string s){ std::string o; for(char c:s){ if(c=='"')o+="\\\""; else if(c=='\\')o+="\\\\"; else o+=c;} return o; }
static std::string num(double x){ if(std::isinf(x)) return "null"; std::ostringstream o;o<<x;return o.str(); }
int main(){
    Request r{"DEMO",100,View::Bullish,30,110,1000,50,Risk::Balanced}; SignalMetrics sig; bool autoMode=false; bool hedgeMode=false; PortfolioGreeks pg; HedgeLimits hl;
    std::vector<OptionQuote> chain; std::vector<double> path; double hedgeCostPerShare=0.01; std::string line;
    while(std::getline(std::cin,line)){
        std::istringstream in(line); std::string k; if(!(in>>k)) continue;
        if(k=="ticker") in>>r.ticker;
        else if(k=="spot") in>>r.spot;
        else if(k=="horizon") in>>r.horizonDays;
        else if(k=="target") in>>r.target;
        else if(k=="maxLoss") in>>r.maxLossBudget;
        else if(k=="ivPercentile") in>>r.ivPercentile;
        else if(k=="riskFreeRate") in>>r.riskFreeRate;
        else if(k=="dividendYield") in>>r.dividendYield;
        else if(k=="view"){ std::string v;in>>v; r.view=v=="bearish"?View::Bearish:v=="bigmove"?View::BigMove:v=="range"?View::Range:View::Bullish; }
        else if(k=="risk"){ std::string v;in>>v; r.risk=v=="conservative"?Risk::Conservative:v=="aggressive"?Risk::Aggressive:Risk::Balanced; }
        else if(k=="auto") autoMode=true;
        else if(k=="hedge") hedgeMode=true;
        else if(k=="portfolio") in>>pg.spot>>pg.delta>>pg.gamma>>pg.vega>>pg.theta;
        else if(k=="limits") in>>hl.deltaBand>>hl.vegaLimit>>hl.thetaLimit>>hl.costBps;
        else if(k=="path"){ double x; while(in>>x) path.push_back(x); }
        else if(k=="hedgeCostPerShare") in>>hedgeCostPerShare;
        else if(k=="signal") in>>sig.return5d>>sig.return20d>>sig.sma20Distance>>sig.sma50Distance>>sig.rsi14>>sig.realizedVol20>>sig.volumeRatio>>sig.flowAvailable;
        else if(k=="option"){
            std::string t; OptionQuote q{}; in>>t>>q.expiryDays>>q.strike>>q.bid>>q.ask>>q.delta>>q.gamma>>q.vega>>q.theta>>q.iv>>q.volume>>q.openInterest;
            q.type=t=="put"?OptionType::Put:OptionType::Call; chain.push_back(q);
        }
    }
    if(hedgeMode){
        auto advice=hedgeAdvisor(pg,hl);
        std::cout<<"{\"advice\":[";
        for(size_t i=0;i<advice.size();i++){ auto const& a=advice[i]; if(i)std::cout<<",";
            std::cout<<"{\"action\":\""<<esc(a.action)<<"\",\"quantity\":"<<num(a.quantity)<<",\"unit\":\""<<esc(a.unit)
              <<"\",\"reason\":\""<<esc(a.reason)<<"\",\"severity\":"<<num(a.severity)<<",\"estimatedCost\":"<<num(a.estimatedCost)
              <<",\"before\":{\"delta\":"<<num(a.before.delta)<<",\"gamma\":"<<num(a.before.gamma)<<",\"vega\":"<<num(a.before.vega)<<",\"theta\":"<<num(a.before.theta)<<"}"
              <<",\"after\":{\"delta\":"<<num(a.after.delta)<<",\"gamma\":"<<num(a.after.gamma)<<",\"vega\":"<<num(a.after.vega)<<",\"theta\":"<<num(a.after.theta)<<"}"
              <<",\"scenarios\":[";
            for(size_t j=0;j<a.scenarios.size();j++){ if(j)std::cout<<","; std::cout<<"{\"spot\":"<<num(a.scenarios[j].spot)<<",\"profit\":"<<num(a.scenarios[j].profit)<<"}"; }
            std::cout<<"]}";
        }
        std::cout<<"]}\n"; return 0;
    }
    AutoDecision decision;
    auto recs=autoMode?autoRecommend(r,sig,chain,decision,3,path,hedgeCostPerShare):recommend(r,chain,3,path,hedgeCostPerShare);
    std::cout<<"{\"ticker\":\""<<esc(r.ticker)<<"\"";
    if(autoMode){
        std::string view=decision.view==View::Bullish?"bullish":decision.view==View::Bearish?"bearish":decision.view==View::BigMove?"bigmove":"range";
        std::cout<<",\"decision\":{\"view\":\""<<view<<"\",\"confidence\":"<<num(decision.confidence)
          <<",\"directionScore\":"<<num(decision.directionScore)<<",\"target\":"<<num(decision.target)
          <<",\"ivPercentile\":"<<num(decision.ivPercentile)<<",\"atmIv\":"<<num(decision.atmIv)
          <<",\"skew\":"<<num(decision.skew)<<",\"putCallVolume\":"<<num(decision.putCallVolume)
          <<",\"putCallOpenInterest\":"<<num(decision.putCallOpenInterest)
          <<",\"expectedMovePct\":"<<num(decision.expectedMovePct)<<",\"activityScore\":"<<num(decision.activityScore)
          <<",\"directionComponents\":{\"return20\":"<<num(decision.directionReturn20)<<",\"sma20\":"<<num(decision.directionSma20)<<",\"sma50\":"<<num(decision.directionSma50)<<",\"rsi\":"<<num(decision.directionRsi)<<",\"flow\":"<<num(decision.directionFlow)<<",\"skew\":"<<num(decision.directionSkew)<<"}"
          <<",\"activityComponents\":{\"direction\":"<<num(decision.activityDirection)<<",\"move5d\":"<<num(decision.activityMove)<<",\"volume\":"<<num(decision.activityVolume)<<",\"realizedVol\":"<<num(decision.activityRealizedVol)<<",\"atmIv\":"<<num(decision.activityIv)<<",\"flow\":"<<num(decision.activityFlow)<<"}"
          <<",\"reasons\":[";
        for(size_t j=0;j<decision.reasons.size();j++){ if(j)std::cout<<","; std::cout<<"\""<<esc(decision.reasons[j])<<"\""; }
        std::cout<<"]}";
    }
    std::cout<<",\"recommendations\":[";
    for(size_t i=0;i<recs.size();i++){
        auto const& x=recs[i]; if(i)std::cout<<",";
        std::cout<<"{\"strategy\":\""<<esc(x.strategy)<<"\",\"exactStrategy\":\""<<esc(x.exactStrategy)<<"\",\"strategyFamily\":\""<<esc(x.strategyFamily)<<"\",\"contracts\":"<<x.contracts
          <<",\"netDebit\":"<<num(x.netDebit)<<",\"maxLoss\":"<<num(x.maxLoss)
          <<",\"maxProfit\":"<<num(x.maxProfit)<<",\"unlimitedProfit\":"<<(x.unlimitedProfit?"true":"false")
          <<",\"targetProfit\":"<<num(x.targetProfit)<<",\"scenarios\":["; 
        for(size_t j=0;j<x.scenarios.size();j++){ if(j)std::cout<<","; std::cout<<"{\"spot\":"<<num(x.scenarios[j].spot)<<",\"profit\":"<<num(x.scenarios[j].profit)<<"}"; }
        std::cout<<"],\"score\":"<<num(x.score)<<",\"scoreComponents\":{\"payoff\":"<<num(x.payoffScore)<<",\"breakeven\":"<<num(x.breakevenScore)<<",\"iv\":"<<num(x.ivScore)<<",\"liquidity\":"<<num(x.liquidityScore)<<",\"greeks\":"<<num(x.greeksScore)<<",\"cost\":"<<num(x.costScore)<<"}"
          <<",\"spreadCost\":"<<num(x.spreadCost)<<",\"delta\":"<<num(x.delta)<<",\"gamma\":"<<num(x.gamma)
          <<",\"vega\":"<<num(x.vega)<<",\"theta\":"<<num(x.theta)<<",\"hedgeShares\":"<<x.hedgeShares<<",\"hedgeNotional\":"<<num(x.hedgeNotional)<<",\"residualDelta\":"<<num(x.residualDelta)<<",\"rebalanceBandShares\":"<<num(x.rebalanceBandShares)<<",\"deltaDrift1Pct\":"<<num(x.deltaDrift1Pct)<<",\"totalVega\":"<<num(x.totalVega)<<",\"totalTheta\":"<<num(x.totalTheta)<<",\"vegaRegime\":\""<<esc(x.vegaRegime)<<"\",\"thetaRegime\":\""<<esc(x.thetaRegime)<<"\""<<",\"breakevens\":[";
        for(size_t j=0;j<x.breakevens.size();j++){ if(j)std::cout<<","; std::cout<<num(x.breakevens[j]); }
        std::cout<<"],\"legs\":[";
        for(size_t j=0;j<x.legs.size();j++){ auto const& l=x.legs[j]; if(j)std::cout<<",";
            std::cout<<"{\"action\":\""<<(l.quantity>0?"Buy":"Sell")<<"\",\"type\":\""<<(l.quote.type==OptionType::Call?"Call":"Put")
              <<"\",\"strike\":"<<num(l.quote.strike)<<",\"expiryDays\":"<<l.quote.expiryDays<<",\"mid\":"<<num(l.quote.mid())<<"}"; }
        std::cout<<"],\"reasons\":[";
        for(size_t j=0;j<x.reasons.size();j++){ if(j)std::cout<<","; std::cout<<"\""<<esc(x.reasons[j])<<"\""; }
        std::cout<<"],\"warnings\":[";
        for(size_t j=0;j<x.warnings.size();j++){ if(j)std::cout<<","; std::cout<<"\""<<esc(x.warnings[j])<<"\""; }
        std::cout<<"],\"hedgeSimulations\":[";
        for(size_t j=0;j<x.hedgeSimulations.size();j++){ auto const& h=x.hedgeSimulations[j]; if(j)std::cout<<",";
            std::cout<<"{\"bandName\":\""<<esc(h.bandName)<<"\",\"bandShares\":"<<num(h.bandShares)<<",\"trades\":"<<h.trades<<",\"hedgeCost\":"<<num(h.hedgeCost)<<",\"hedgedPnl\":"<<num(h.hedgedPnl)<<",\"unhedgedPnl\":"<<num(h.unhedgedPnl)<<",\"worstDailyPnl\":"<<num(h.worstDailyPnl)<<",\"pnlStdDev\":"<<num(h.pnlStdDev)<<"}"; }
        std::cout<<"]}";
    }
    std::cout<<"]}\n";
}
