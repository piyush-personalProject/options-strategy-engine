#pragma once
#include <string>
#include <vector>

namespace ore {
enum class View { Bullish, Bearish, BigMove, Range };
enum class Risk { Conservative, Balanced, Aggressive };
enum class OptionType { Call, Put };

struct OptionQuote {
    OptionType type; int expiryDays; double strike; double bid; double ask;
    double delta; double gamma; double vega; double theta; double iv;
    long volume; long openInterest;
    [[nodiscard]] double mid() const { return (bid + ask) / 2.0; }
};
struct Request {
    std::string ticker; double spot; View view; int horizonDays;
    double target; double maxLossBudget; double ivPercentile; Risk risk; double riskFreeRate=0.04; double dividendYield=0.0;
};
struct Leg { OptionQuote quote; int quantity; }; // +1 long, -1 short
struct Scenario { double spot{}; double profit{}; }; // expiry profit per structure
struct HedgeSimulation { std::string bandName; double bandShares{}; int trades{}; double hedgeCost{}; double hedgedPnl{}; double unhedgedPnl{}; double worstDailyPnl{}; double pnlStdDev{}; };
struct Recommendation {
    std::string strategy; std::string exactStrategy; std::string strategyFamily; std::vector<Leg> legs; int contracts{};
    double netDebit{}; double maxLoss{}; double maxProfit{}; bool unlimitedProfit{};
    std::vector<double> breakevens; double targetProfit{}; std::vector<Scenario> scenarios; double delta{}; double gamma{}; double vega{}; double theta{}; int hedgeShares{}; double hedgeNotional{}; double residualDelta{}; double rebalanceBandShares{}; double deltaDrift1Pct{}; double totalVega{}; double totalTheta{}; std::string vegaRegime; std::string thetaRegime;
    double spreadCost{}; double score{}; double payoffScore{}; double breakevenScore{}; double ivScore{};
    double liquidityScore{}; double greeksScore{}; double costScore{};
    std::vector<std::string> reasons; std::vector<std::string> warnings; std::vector<HedgeSimulation> hedgeSimulations;
};
struct SignalMetrics {
    double return5d{}; double return20d{}; double sma20Distance{}; double sma50Distance{};
    double rsi14{50}; double realizedVol20{}; double volumeRatio{1}; bool flowAvailable{true};
};
struct AutoDecision {
    View view{View::Range}; double confidence{}; double directionScore{};
    double target{}; double ivPercentile{}; double atmIv{}; double skew{};
    double putCallVolume{}; double putCallOpenInterest{}; double expectedMovePct{}; double activityScore{};
    double directionReturn20{}; double directionSma20{}; double directionSma50{}; double directionRsi{};
    double directionFlow{}; double directionSkew{}; double activityDirection{}; double activityMove{};
    double activityVolume{}; double activityRealizedVol{}; double activityIv{}; double activityFlow{};
    std::vector<std::string> reasons;
};
std::vector<Recommendation> recommend(const Request& request, const std::vector<OptionQuote>& chain, std::size_t limit = 3, const std::vector<double>& spotPath = {}, double hedgeCostPerShare = 0.01);
std::vector<Recommendation> autoRecommend(Request request, const SignalMetrics& signal,
                                          const std::vector<OptionQuote>& chain, AutoDecision& decision,
                                          std::size_t limit = 3, const std::vector<double>& spotPath = {}, double hedgeCostPerShare = 0.01);
struct PortfolioGreeks { double spot{}; double delta{}; double gamma{}; double vega{}; double theta{}; };
struct HedgeLimits { double deltaBand{100}; double vegaLimit{700}; double thetaLimit{250}; double costBps{5}; };
struct HedgeAdvice { std::string action; double quantity{}; std::string unit; std::string reason; double severity{}; double estimatedCost{}; PortfolioGreeks before; PortfolioGreeks after; std::vector<Scenario> scenarios; };
std::vector<HedgeAdvice> hedgeAdvisor(const PortfolioGreeks& g,const HedgeLimits& limits);
double expiryPayoff(const Recommendation& rec, double terminalSpot); // per structure, dollars
}
