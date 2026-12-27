#include "engine.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>
#include <sstream>
#include <iomanip>

namespace ore {
namespace {
double clamp(double x,double lo,double hi){ return std::max(lo,std::min(hi,x)); }
double normCdf(double x){ return 0.5*std::erfc(-x/std::sqrt(2.0)); }
double normPdf(double x){ return std::exp(-0.5*x*x)/std::sqrt(2*3.141592653589793); }
void enrichGreeks(const Request& r,OptionQuote& q){
    if(!(q.delta==0 && q.gamma==0 && q.vega==0 && q.theta==0) || q.iv<=0 || r.spot<=0 || q.strike<=0) return;
    double t=std::max(q.expiryDays,1)/365.0, vol=q.iv;
    double d1=(std::log(r.spot/q.strike)+(r.riskFreeRate-r.dividendYield+0.5*vol*vol)*t)/(vol*std::sqrt(t));
    double d2=d1-vol*std::sqrt(t);
    double discQ=std::exp(-r.dividendYield*t), discR=std::exp(-r.riskFreeRate*t);
    q.delta=q.type==OptionType::Call?discQ*normCdf(d1):-discQ*normCdf(-d1);
    q.gamma=discQ*normPdf(d1)/(r.spot*vol*std::sqrt(t));
    q.vega=r.spot*discQ*normPdf(d1)*std::sqrt(t)/100.0; // per vol point, per share
    double common=-(r.spot*discQ*normPdf(d1)*vol)/(2*std::sqrt(t));
    q.theta=(q.type==OptionType::Call
        ? common-r.riskFreeRate*q.strike*discR*normCdf(d2)+r.dividendYield*r.spot*discQ*normCdf(d1)
        : common+r.riskFreeRate*q.strike*discR*normCdf(-d2)-r.dividendYield*r.spot*discQ*normCdf(-d1))/365.0;
}
bool liquid(const OptionQuote& q){
    if(q.bid<=0 || q.ask<=q.bid || q.expiryDays<=0) return false;
    double spreadPct=(q.ask-q.bid)/q.mid();
    // Premarket live chains often show volume=0 before the open; deep open
    // interest is enough evidence of a tradable contract then.
    return spreadPct<=0.25 && (q.volume>=50 || q.openInterest>=500);
}
double intrinsic(const OptionQuote& q,double s){
    return q.type==OptionType::Call ? std::max(s-q.strike,0.0) : std::max(q.strike-s,0.0);
}
std::string fmt(double x,int p=2){ std::ostringstream o;o<<std::fixed<<std::setprecision(p)<<x;return o.str(); }
std::string legName(const Leg& l){
    std::ostringstream o;o<<(l.quantity>0?"Buy ":"Sell ")<<fmt(l.quote.strike,0)<<' '
      <<(l.quote.type==OptionType::Call?"Call":"Put")<<" "<<l.quote.expiryDays<<"DTE";
    return o.str();
}
Recommendation build(const Request& r,std::string strategy,std::vector<Leg> legs){
    Recommendation rec; rec.strategy=std::move(strategy); rec.legs=std::move(legs);
    double debitPerShare=0;
    for(auto const& l:rec.legs){
        debitPerShare += l.quantity*l.quote.mid();
        rec.delta += l.quantity*l.quote.delta*100;
        rec.gamma += l.quantity*l.quote.gamma*100;
        rec.vega += l.quantity*l.quote.vega*100;
        rec.theta += l.quantity*l.quote.theta*100;
    }
    rec.netDebit=debitPerShare*100;
    for(auto const& l:rec.legs) rec.spreadCost += (l.quote.ask-l.quote.bid)/2*100;
    auto payoff=[&](double s){
        double v=-debitPerShare;
        for(auto const& l:rec.legs) v += l.quantity*intrinsic(l.quote,s);
        return v*100;
    };
    double hi=std::max(r.spot*3.0, r.target*1.5);
    double best=-1e100, worst=1e100; double prevS=0, prevP=payoff(0);
    worst=std::min(worst,prevP); best=std::max(best,prevP);
    for(int i=1;i<=1200;i++){
        double s=hi*i/1200.0, p=payoff(s);
        best=std::max(best,p); worst=std::min(worst,p);
        if((prevP<0 && p>=0)||(prevP>0 && p<=0)){
            double root=prevS+(s-prevS)*(0-prevP)/(p-prevP);
            if(rec.breakevens.empty() || std::abs(root-rec.breakevens.back())>0.25) rec.breakevens.push_back(root);
        }
        prevS=s; prevP=p;
    }
    double slope=0;
    for(auto const& l:rec.legs) if(l.quote.type==OptionType::Call) slope+=l.quantity;
    rec.unlimitedProfit=slope>0;
    rec.maxProfit=rec.unlimitedProfit?std::numeric_limits<double>::infinity():best;
    rec.maxLoss=std::max(0.0,-worst);
    if(rec.maxLoss<=0) rec.maxLoss=std::max(rec.netDebit,1.0);
    rec.contracts=static_cast<int>(std::floor(r.maxLossBudget/rec.maxLoss));
    rec.targetProfit=payoff(r.target);
    for(double f:{0.8,0.9,1.0,1.1,1.2}) rec.scenarios.push_back({r.spot*f,payoff(r.spot*f)});
    return rec;
}

double bsPriceDelta(const Request& r,const OptionQuote& q,double spot,int elapsedDays,double& delta){
    int days=std::max(q.expiryDays-elapsedDays,0);
    if(days==0){ delta=q.type==OptionType::Call?(spot>q.strike?1:0):(spot<q.strike?-1:0); return intrinsic(q,spot); }
    double t=days/365.0, vol=q.iv>0?q.iv:0.30;
    double d1=(std::log(spot/q.strike)+(r.riskFreeRate-r.dividendYield+0.5*vol*vol)*t)/(vol*std::sqrt(t));
    double d2=d1-vol*std::sqrt(t); double discQ=std::exp(-r.dividendYield*t), discR=std::exp(-r.riskFreeRate*t);
    delta=q.type==OptionType::Call?discQ*normCdf(d1):-discQ*normCdf(-d1);
    return q.type==OptionType::Call?spot*discQ*normCdf(d1)-q.strike*discR*normCdf(d2)
                                   :q.strike*discR*normCdf(-d2)-spot*discQ*normCdf(-d1);
}
void simulateHedge(const Request& r,Recommendation& rec,const std::vector<double>& path,double costPerShare){
    if(path.size()<2) return;
    auto valueDelta=[&](double spot,int elapsed,double& totalDelta){
        double v=0; totalDelta=0;
        for(auto const& l:rec.legs){ double d=0; double px=bsPriceDelta(r,l.quote,spot,elapsed,d); v+=l.quantity*px*100; totalDelta+=l.quantity*d*100; }
        return v*rec.contracts;
    };
    double d0=0; double v0=valueDelta(path[0],0,d0); d0*=rec.contracts;
    double dend=0; double vend=valueDelta(path.back(),static_cast<int>(path.size())-1,dend);
    double unhedged=vend-v0;
    for(auto [name,mult] : {std::pair<std::string,double>{"Tight",0.5},{"Medium",1.0},{"Wide",2.0}}){
        HedgeSimulation hs; hs.bandName=name; hs.bandShares=rec.rebalanceBandShares*mult; hs.unhedgedPnl=unhedged;
        int shares=static_cast<int>(std::llround(-d0)); hs.trades=1; hs.hedgeCost=std::abs(shares)*costPerShare;
        double prevValue=v0,totalPnl=-hs.hedgeCost; std::vector<double> daily;
        for(size_t i=1;i<path.size();i++){
            double delta=0; double value=valueDelta(path[i],static_cast<int>(i),delta); delta*=rec.contracts;
            double day=(value-prevValue)+shares*(path[i]-path[i-1]);
            if(std::abs(delta+shares)>hs.bandShares){
                int target=static_cast<int>(std::llround(-delta)); int trade=target-shares;
                if(trade!=0){ double c=std::abs(trade)*costPerShare; hs.hedgeCost+=c; day-=c; shares=target; hs.trades++; }
            }
            daily.push_back(day); totalPnl+=day; prevValue=value;
        }
        double unwind=std::abs(shares)*costPerShare; hs.hedgeCost+=unwind; totalPnl-=unwind;
        hs.hedgedPnl=totalPnl;
        hs.worstDailyPnl=daily.empty()?0:*std::min_element(daily.begin(),daily.end());
        double mean=std::accumulate(daily.begin(),daily.end(),0.0)/std::max<size_t>(daily.size(),1);
        double var=0; for(double x:daily) var+=(x-mean)*(x-mean);
        hs.pnlStdDev=daily.empty()?0:std::sqrt(var/daily.size());
        rec.hedgeSimulations.push_back(hs);
    }
}
void score(const Request& r,Recommendation& rec,const std::vector<double>& path={},double hedgeCostPerShare=0.01){
    double rr=rec.unlimitedProfit?3.0:rec.maxProfit/std::max(rec.maxLoss,1.0);
    double targetRr=rec.targetProfit/std::max(rec.maxLoss,1.0);
    rec.payoffScore=15*clamp(rr/2.5,0,1)+10*clamp(targetRr/1.5,0,1);
    double avgIv=0; for(auto const& l:rec.legs) avgIv+=l.quote.iv; avgIv/=rec.legs.size();
    double expected=r.spot*avgIv*std::sqrt(std::max(r.horizonDays,1)/365.0);
    double nearest=1e100;
    for(double b:rec.breakevens) nearest=std::min(nearest,std::abs(b-r.spot));
    if(nearest>1e90) nearest=expected*2;
    rec.breakevenScore=20*clamp(1.15-nearest/std::max(expected,1.0),0,1);
    bool spread=rec.legs.size()>1;
    double ivFit=spread ? (0.35+0.65*r.ivPercentile/100.0) : (1.0-r.ivPercentile/130.0);
    rec.ivScore=15*clamp(ivFit,0,1);
    double liq=0;
    for(auto const& l:rec.legs){
        double spreadPct=(l.quote.ask-l.quote.bid)/l.quote.mid();
        double s=0.55*clamp(1-spreadPct/0.20,0,1)+0.25*clamp(std::log10(l.quote.volume+1)/4,0,1)
                +0.20*clamp(std::log10(l.quote.openInterest+1)/5,0,1);
        liq+=s;
    }
    rec.liquidityScore=15*liq/rec.legs.size();
    double deltaMag=r.risk==Risk::Conservative?35:r.risk==Risk::Aggressive?55:45;
    double desiredDelta=r.view==View::Bullish?deltaMag:r.view==View::Bearish?-deltaMag:0;
    double deltaFit=1-clamp(std::abs(rec.delta-desiredDelta)/90.0,0,1);
    // Range structures should be short gamma; long-vol structures long gamma.
    double gammaFit=r.view==View::Range?clamp(-rec.gamma/2.0,0,1):clamp(rec.gamma/4.0,0,1);
    rec.greeksScore=15*(0.7*deltaFit+0.3*gammaFit);
    double thetaBurden=std::abs(rec.theta)/std::max(rec.maxLoss,1.0);
    double spreadBurden=rec.spreadCost/std::max(rec.maxLoss,1.0);
    rec.costScore=10*clamp(1-thetaBurden*10-spreadBurden*0.8,0,1);
    int expiry=rec.legs.front().quote.expiryDays;
    double expiryPenalty=expiry<r.horizonDays?12:std::max(0.0,(expiry-(r.horizonDays+35))/8.0);
    double totalDelta=rec.delta*rec.contracts; rec.hedgeShares=static_cast<int>(std::llround(-totalDelta)); rec.hedgeNotional=std::abs(rec.hedgeShares)*r.spot; rec.residualDelta=totalDelta+rec.hedgeShares; double totalGamma=rec.gamma*rec.contracts; rec.deltaDrift1Pct=totalGamma*r.spot*0.01; rec.rebalanceBandShares=std::max(10.0,std::abs(rec.deltaDrift1Pct));
    rec.totalVega=rec.vega*rec.contracts; rec.totalTheta=rec.theta*rec.contracts;
    rec.vegaRegime=rec.totalVega>10?"Long vol":rec.totalVega<-10?"Short vol":"Vol neutral";
    rec.thetaRegime=rec.totalTheta<-5?"Paying theta":rec.totalTheta>5?"Collecting theta":"Theta neutral";
    rec.score=clamp(rec.payoffScore+rec.breakevenScore+rec.ivScore+rec.liquidityScore+rec.greeksScore+rec.costScore-expiryPenalty,0,100);
    if(r.view==View::Bullish){ rec.strategyFamily="Bullish trend"; rec.exactStrategy="Trend-following bullish defined-risk "+rec.strategy; }
    else if(r.view==View::Bearish){ rec.strategyFamily="Bearish trend"; rec.exactStrategy="Trend-following bearish defined-risk "+rec.strategy; }
    else if(r.view==View::BigMove){ rec.strategyFamily="Big Move / long volatility"; rec.exactStrategy="Long-volatility defined-risk "+rec.strategy; }
    else { rec.strategyFamily="Range / short volatility"; rec.exactStrategy="Range-bound short-volatility defined-risk "+rec.strategy; }
    simulateHedge(r,rec,path,hedgeCostPerShare);
    rec.reasons.push_back("Score "+fmt(rec.score,0)+"/100: payoff "+fmt(rec.payoffScore,0)+", breakeven "+fmt(rec.breakevenScore,0)+", IV "+fmt(rec.ivScore,0)+", liquidity "+fmt(rec.liquidityScore,0));
    if(spread && r.ivPercentile>=60) rec.reasons.push_back("Spread sells expensive IV instead of paying full premium");
    if(!spread && r.ivPercentile<=40) rec.reasons.push_back("Long premium is relatively cheap at this IV percentile");
    if(rec.totalVega>10 && r.ivPercentile<=40) rec.reasons.push_back("Long vega is favoured because IV proxy is low");
    if(rec.totalVega<-10 && r.ivPercentile>=60) rec.reasons.push_back("Short vega is favoured because IV proxy is high");
    if(rec.totalTheta>5 && rec.gamma<0) rec.reasons.push_back("Collects theta, but short gamma means large moves hurt");
    if(rec.totalVega>10 && r.ivPercentile>=75) rec.warnings.push_back("Long vega at high IV proxy: IV crush can hurt even if direction is right");
    if(rec.totalVega<-10 && r.ivPercentile<=35) rec.warnings.push_back("Short vega at low IV proxy: volatility expansion can hurt");
    if(rec.totalTheta<-5) rec.reasons.push_back("Paying theta: move must arrive before time decay dominates");
    if(expiry<r.horizonDays) rec.warnings.push_back("Expiry is before your horizon");
    if(r.ivPercentile>=75 && !spread) rec.warnings.push_back("High IV: premium and IV-crush risk are elevated");
    if(std::abs(rec.theta)>rec.maxLoss*0.025) rec.warnings.push_back("Theta decay is material versus max loss");
    if(std::abs(rec.deltaDrift1Pct)>=25) rec.warnings.push_back("High gamma: delta hedge becomes stale quickly; rebalance after small spot moves");
    for(auto const& l:rec.legs) if(l.quote.volume<50){ rec.warnings.push_back("Low volume today (premarket?): check live spread before any order"); break; }
    for(auto const& l:rec.legs) if(l.quote.volume<50) { rec.warnings.push_back("Low option volume; check live liquidity"); break; }
    rec.warnings.push_back("Use a limit order near mid; do not chase");
}
}
std::vector<Recommendation> autoRecommend(Request r,const SignalMetrics& sig,
                                          const std::vector<OptionQuote>& chain,AutoDecision& d,
                                          std::size_t limit,const std::vector<double>& path,double hedgeCostPerShare){
    // Option-chain metrics: ATM IV, 5% skew, put/call activity.
    double atmDist=1e100, atmIvSum=0; int atmCount=0;
    double callVol=0,putVol=0,callOi=0,putOi=0;
    double putSkewIv=0,callSkewIv=0,putSkewDist=1e100,callSkewDist=1e100;
    for(auto const& q:chain){
        if(q.iv<=0 || q.bid<=0 || q.ask<=q.bid) continue;
        double dist=std::abs(q.strike-r.spot);
        if(dist<atmDist){atmDist=dist;atmIvSum=q.iv;atmCount=1;}
        else if(dist==atmDist){atmIvSum+=q.iv;atmCount++;}
        if(q.type==OptionType::Call){callVol+=q.volume;callOi+=q.openInterest;
            double sd=std::abs(q.strike-r.spot*1.05); if(sd<callSkewDist){callSkewDist=sd;callSkewIv=q.iv;}}
        else {putVol+=q.volume;putOi+=q.openInterest;
            double sd=std::abs(q.strike-r.spot*0.95); if(sd<putSkewDist){putSkewDist=sd;putSkewIv=q.iv;}}
    }
    d.atmIv=atmCount?atmIvSum/atmCount:0;
    d.skew=(putSkewIv&&callSkewIv)?putSkewIv-callSkewIv:0;
    d.putCallVolume=(sig.flowAvailable&&callVol>0)?putVol/callVol:0;
    d.putCallOpenInterest=(sig.flowAvailable&&callOi>0)?putOi/callOi:0;
    double volRatio=(sig.realizedVol20>0&&d.atmIv>0)?d.atmIv/sig.realizedVol20:1;
    d.ivPercentile=clamp(50+45*(volRatio-1),5,95);
    d.expectedMovePct=d.atmIv*std::sqrt(std::max(r.horizonDays,1)/365.0);

    d.directionReturn20=35*std::tanh(sig.return20d/0.08);
    d.directionSma20=20*std::tanh(sig.sma20Distance/0.05);
    d.directionSma50=15*std::tanh(sig.sma50Distance/0.08);
    d.directionRsi=clamp((sig.rsi14-50)/3,-10,10);
    d.directionFlow=0;
    if(d.putCallVolume>0) d.directionFlow+=clamp((1-d.putCallVolume)*12,-12,12);
    if(d.putCallOpenInterest>0) d.directionFlow+=clamp((1-d.putCallOpenInterest)*6,-6,6);
    d.directionSkew=-clamp(d.skew*80,-8,8); // expensive downside puts = hedging/fear
    double direction=d.directionReturn20+d.directionSma20+d.directionSma50+d.directionRsi+d.directionFlow+d.directionSkew;
    d.directionScore=direction;

    if(direction>=25) d.view=View::Bullish;
    else if(direction<=-25) d.view=View::Bearish;
    else if(volRatio<0.90 && (sig.realizedVol20>0.25 || std::abs(sig.return5d)>0.04)) d.view=View::BigMove;
    else d.view=View::Range;
    d.confidence=clamp(45+std::abs(direction)*0.55,45,92);
    double flowImbalance=d.putCallVolume>0?clamp(std::abs(std::log(d.putCallVolume)),0,1):0;
    d.activityDirection=30*clamp(std::abs(direction)/80,0,1);
    d.activityMove=20*clamp(std::abs(sig.return5d)/0.08,0,1);
    d.activityVolume=15*clamp((sig.volumeRatio-0.8)/1.2,0,1);
    d.activityRealizedVol=15*clamp(sig.realizedVol20/0.60,0,1);
    d.activityIv=10*clamp(d.atmIv/0.60,0,1);
    d.activityFlow=10*flowImbalance;
    d.activityScore=clamp(d.activityDirection+d.activityMove+d.activityVolume+d.activityRealizedVol+d.activityIv+d.activityFlow,0,100);
    if(d.view==View::Bullish) d.target=r.spot*(1+std::max(0.03,d.expectedMovePct*0.8));
    else if(d.view==View::Bearish) d.target=r.spot*(1-std::max(0.03,d.expectedMovePct*0.8));
    else if(d.view==View::BigMove) d.target=r.spot*(1+d.expectedMovePct);
    else d.target=r.spot;

    d.reasons.push_back("Trend: 20d return "+fmt(sig.return20d*100,1)+"%, spot vs SMA20 "+fmt(sig.sma20Distance*100,1)+"%, SMA50 "+fmt(sig.sma50Distance*100,1)+"%, RSI "+fmt(sig.rsi14,0));
    d.reasons.push_back("Volatility: ATM IV "+fmt(d.atmIv*100,1)+"% vs realized vol "+fmt(sig.realizedVol20*100,1)+"%, IV percentile proxy "+fmt(d.ivPercentile,0));
    d.reasons.push_back("Option chain: skew "+fmt(d.skew*100,1)+" vol pts"+(d.putCallVolume>0?", put/call volume "+fmt(d.putCallVolume,2):", put/call flow unavailable from this source"));
    d.reasons.push_back("Activity score "+fmt(d.activityScore,0)+"/100 from direction, 5d move, volume ratio, realized vol, ATM IV and put/call imbalance");
    d.reasons.push_back("Direction score "+fmt(direction,0)+" -> "+(d.view==View::Bullish?"Bullish":d.view==View::Bearish?"Bearish":d.view==View::BigMove?"Big move":"Range"));

    r.view=d.view; r.target=d.target; r.ivPercentile=d.ivPercentile;
    return recommend(r,chain,limit,path,hedgeCostPerShare);
}
double expiryPayoff(const Recommendation& rec,double terminalSpot){
    double v=-rec.netDebit/100.0;
    for(auto const& l:rec.legs) v+=l.quantity*intrinsic(l.quote,terminalSpot);
    return v*100;
}
std::vector<Recommendation> recommend(const Request& r,const std::vector<OptionQuote>& chain,std::size_t limit,const std::vector<double>& path,double hedgeCostPerShare){
    std::vector<OptionQuote> q;
    for(auto x:chain){ enrichGreeks(r,x); if(liquid(x)) q.push_back(x); }
    std::vector<Recommendation> out;
    auto add=[&](std::string name,std::vector<Leg> legs){
        auto rec=build(r,std::move(name),std::move(legs));
        if(rec.contracts>=1 && rec.netDebit>0 && rec.spreadCost<=0.60*rec.maxLoss){ score(r,rec,path,hedgeCostPerShare); out.push_back(std::move(rec)); }
    };
    if(r.view==View::Bullish){
        for(auto const& a:q) if(a.type==OptionType::Call){
            add("Long Call",{{a,1}});
            for(auto const& b:q) if(b.type==OptionType::Call && b.expiryDays==a.expiryDays && b.strike>a.strike)
                add("Bull Call Spread",{{a,1},{b,-1}});
        }
    } else if(r.view==View::Bearish){
        for(auto const& a:q) if(a.type==OptionType::Put){
            add("Long Put",{{a,1}});
            for(auto const& b:q) if(b.type==OptionType::Put && b.expiryDays==a.expiryDays && b.strike<a.strike)
                add("Bear Put Spread",{{a,1},{b,-1}});
        }
    } else if(r.view==View::BigMove){
        for(auto const& c:q) if(c.type==OptionType::Call)
            for(auto const& p:q) if(p.type==OptionType::Put && p.expiryDays==c.expiryDays && std::abs(c.strike-p.strike)<=r.spot*0.12)
                add(c.strike==p.strike?"Long Straddle":"Long Strangle",{{c,1},{p,1}});
    } else {
        // Defined-risk iron condor: long wings, short inner strikes.
        for(auto const& lp:q) if(lp.type==OptionType::Put)
         for(auto const& sp:q) if(sp.type==OptionType::Put && sp.expiryDays==lp.expiryDays && sp.strike>lp.strike && sp.strike<r.spot*0.975 && sp.strike-lp.strike>=r.spot*0.015)
          for(auto const& sc:q) if(sc.type==OptionType::Call && sc.expiryDays==lp.expiryDays && sc.strike>r.spot*1.025)
           for(auto const& lc:q) if(lc.type==OptionType::Call && lc.expiryDays==lp.expiryDays && lc.strike>sc.strike && lc.strike-sc.strike>=r.spot*0.015){
               auto rec=build(r,"Iron Condor",{{lp,1},{sp,-1},{sc,-1},{lc,1}});
               // build() sizes debit structures; condor is a credit, so handle separately.
               if(rec.netDebit<0 && rec.maxLoss>0 && rec.spreadCost<=0.60*rec.maxLoss){
                   rec.contracts=static_cast<int>(std::floor(r.maxLossBudget/rec.maxLoss));
                   if(rec.contracts>=1){ score(r,rec,path,hedgeCostPerShare); out.push_back(std::move(rec)); }
               }
           }
    }
    std::sort(out.begin(),out.end(),[](auto const& a,auto const& b){return a.score>b.score;});
    // Avoid three near-identical structures: keep best per strategy first, then fill.
    std::vector<Recommendation> picked; std::vector<std::string> seen;
    for(auto const& rec:out) if(std::find(seen.begin(),seen.end(),rec.strategy)==seen.end()){
        picked.push_back(rec); seen.push_back(rec.strategy); if(picked.size()==limit) return picked;
    }
    for(auto const& rec:out){
        if(picked.size()==limit) break;
        bool duplicate=false;
        for(auto const& p:picked) if(p.strategy==rec.strategy && p.legs.size()==rec.legs.size()){
            duplicate=true;
            for(size_t i=0;i<p.legs.size();i++)
                if(p.legs[i].quantity!=rec.legs[i].quantity || p.legs[i].quote.strike!=rec.legs[i].quote.strike || p.legs[i].quote.type!=rec.legs[i].quote.type) duplicate=false;
        }
        if(!duplicate) picked.push_back(rec);
    }
    return picked;
}
std::vector<HedgeAdvice> hedgeAdvisor(const PortfolioGreeks& g,const HedgeLimits& lim){
    std::vector<HedgeAdvice> out;
    auto scenarios=[&](const PortfolioGreeks& x){
        std::vector<Scenario> v;
        for(double f:{-0.05,-0.02,0.02,0.05}){ double ds=g.spot*f; v.push_back({g.spot+ds,x.delta*ds+0.5*x.gamma*ds*ds}); }
        return v;
    };
    if(std::abs(g.delta)>lim.deltaBand){
        HedgeAdvice a; a.action=g.delta>0?"Sell shares (delta hedge)":"Buy shares (delta hedge)";
        a.quantity=std::abs(std::llround(g.delta)); a.unit="shares";
        a.reason="Portfolio delta "+fmt(g.delta,0)+" is outside ±"+fmt(lim.deltaBand,0)+" band";
        a.severity=std::abs(g.delta)/std::max(lim.deltaBand,1.0);
        a.estimatedCost=a.quantity*g.spot*lim.costBps/10000.0; a.before=g; a.after=g; a.after.delta=g.delta-std::llround(g.delta);
        a.scenarios=scenarios(a.after); out.push_back(a);
    }
    double drift=std::abs(g.gamma*g.spot*0.01);
    if(drift>=25){
        double reducePct=100*(1-25/drift);
        HedgeAdvice a; a.action="Reduce gamma / tighten rebalance band"; a.quantity=reducePct; a.unit="% position reduction to reach 25-share drift";
        a.reason="1% spot move changes delta by "+fmt(drift,0)+" shares; hedge becomes stale quickly";
        a.severity=drift/25; a.before=g; a.after=g; a.after.gamma=g.gamma*25/drift; a.after.delta=g.delta*(1-reducePct/100);
        a.after.vega=g.vega*(1-reducePct/100); a.after.theta=g.theta*(1-reducePct/100); a.scenarios=scenarios(a.after); out.push_back(a);
    }
    if(std::abs(g.vega)>lim.vegaLimit){
        double excess=std::abs(g.vega)-lim.vegaLimit;
        HedgeAdvice a; a.action=g.vega>0?"Sell options / reduce long vega":"Buy options / reduce short vega";
        a.quantity=std::ceil(excess/20.0); a.unit="approx contracts at $20 vega each";
        a.reason="Vega $"+fmt(g.vega,0)+"/vol pt exceeds ±$"+fmt(lim.vegaLimit,0)+" limit";
        a.severity=std::abs(g.vega)/std::max(lim.vegaLimit,1.0); a.before=g; a.after=g;
        a.after.vega=g.vega>0?lim.vegaLimit:-lim.vegaLimit; a.scenarios=scenarios(a.after); out.push_back(a);
    }
    if(g.theta<-lim.thetaLimit){
        double reducePct=100*(1-lim.thetaLimit/std::abs(g.theta));
        HedgeAdvice a; a.action="Roll or close / reduce theta bleed"; a.quantity=reducePct; a.unit="% position reduction to reach theta limit";
        a.reason="Theta $"+fmt(g.theta,0)+"/day exceeds -$"+fmt(lim.thetaLimit,0)+"/day limit";
        a.severity=std::abs(g.theta)/std::max(lim.thetaLimit,1.0); a.before=g; a.after=g;
        double keep=1-reducePct/100; a.after.delta*=keep; a.after.gamma*=keep; a.after.vega*=keep; a.after.theta=-lim.thetaLimit;
        a.scenarios=scenarios(a.after); out.push_back(a);
    }
    if(out.empty()){
        HedgeAdvice a; a.action="Do nothing"; a.quantity=0; a.unit=""; a.reason="Delta, gamma drift, vega and theta are within limits";
        a.severity=0; a.before=g; a.after=g; a.scenarios=scenarios(g); out.push_back(a);
    }
    std::sort(out.begin(),out.end(),[](auto const& a,auto const& b){return a.severity>b.severity;});
    return out;
}
}
