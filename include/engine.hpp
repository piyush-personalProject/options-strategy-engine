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
struct Recommendation {
    std::string strategy; std::vector<Leg> legs; int contracts{};
    double netDebit{}; double maxLoss{}; double maxProfit{}; bool unlimitedProfit{};
    std::vector<double> breakevens; double targetProfit{}; std::vector<Scenario> scenarios; double delta{}; double gamma{}; double vega{}; double theta{};
    double score{}; double payoffScore{}; double breakevenScore{}; double ivScore{};
    double liquidityScore{}; double greeksScore{}; double costScore{};
    std::vector<std::string> reasons; std::vector<std::string> warnings;
};
std::vector<Recommendation> recommend(const Request& request, const std::vector<OptionQuote>& chain, std::size_t limit = 3);
double expiryPayoff(const Recommendation& rec, double terminalSpot); // per structure, dollars
}
