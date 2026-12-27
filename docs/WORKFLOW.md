OPTIONS RECOMMENDATION ENGINE - DETAILED WORKFLOW

Purpose
Pure-quant C++20 engine. No AI/ML/LLM. No order placement.
It recommends defined-risk option structures from ticker + view + horizon + target + max-loss budget + IV percentile + option chain.
Output is top 3 structures with score, legs, contracts, net debit/credit, max loss/profit, breakevens, Greeks, target profit, scenarios, reasons and warnings.

Architecture
UI (HTML/CSS/vanilla JS)
  -> Python local bridge (bridge/server.py, stdlib only, no recommendation logic)
  -> C++ CLI (ore_cli)
  -> C++ engine (include/engine.hpp, src/engine.cpp)
  -> JSON back to UI

Data adapters in Python bridge:
- Manual chain typed/edited in UI
- Tiger live local chain: bridge/tiger_adapter.py
- DoltHub free EOD historical chain: bridge/dolthub_adapter.py
- MarketData delayed/historical chain: bridge/delayed_adapter.py

Setup on Windows
1. Unzip options-strategy-engine.zip.
2. Open PowerShell in project folder.
3. Build C++:
   cmake -S . -B build
   cmake --build build --config Release
4. Run tests:
   .\build\Release\ore_tests.exe
5. Optional Tiger/MarketData credentials:
   pip install -r requirements.txt
   copy .env.example .env
   Fill .env locally. Never commit .env. Never send keys/private key in chat.
6. Start UI:
   python bridge\server.py
7. Open browser:
   http://127.0.0.1:8765

Analyzer inputs
- Ticker: underlying symbol, e.g. NVDA, AAPL, TQQQ, SOXL.
- Spot: current/historical underlying price. Data adapters overwrite it when chain loads.
- View:
  Bullish = expect up
  Bearish = expect down
  Big move = expect large move either direction
  Range = expect sideways
- Horizon days: how many days you expect thesis to play out.
- Target: price target by horizon/expiry.
- Max loss $: total risk budget. Engine sizes contracts so max loss <= budget.
- IV percentile: 0-100, manual input. High IV favours spreads/defined-risk premium selling structures; low IV favours long premium.
- Risk:
  Conservative desired delta about 35
  Balanced desired delta about 45
  Aggressive desired delta about 55

Workflow A - Manual Analyzer, fastest demo
1. Open UI. Synthetic NVDA preset is already loaded.
2. Change ticker/spot/view/horizon/target/max loss/IV percentile/risk if needed.
3. Edit option chain rows manually, or Add option.
   Each row: type, DTE, strike, bid, ask, delta, gamma, vega, theta, IV, volume, open interest.
4. Click Get top 3 recommendations.
5. Read top 3 cards.

Workflow B - Tiger live chain
Use when market is open / you want current chain.
1. Fill Tiger credentials in local .env and ensure US options data permission.
2. Enter ticker and horizon days.
3. Click Load Tiger live chain.
4. Adapter loads spot, expirations, bid/ask/IV/volume/open interest.
5. It chooses expiry after horizon, filters strikes near spot.
6. Tiger provider Greeks are deprecated/daily, so Greeks load as zero and C++ calculates Black-Scholes Greeks from IV.
7. IV percentile remains manual; update it yourself.
8. Click Get top 3 recommendations.
Note: Tiger has no historical chain snapshot by date, so Tiger is live/current only.

Workflow C - DoltHub free EOD historical chain
Use for previous-day chain, no token.
1. Enter ticker and horizon days.
2. Pick Historical entry date = previous trading day.
3. Click Load DoltHub free EOD.
4. First load per ticker/date can take about 1 minute. Result is cached in data/cache/dolthub/.
5. Adapter queries DoltHub SQL API for that ticker/date, chooses expiry after horizon, filters strikes within 30% of inferred spot.
6. Spot is inferred by put-call parity because source has no underlying spot.
7. Volume/open interest are unavailable in source, so neutral liquidity is assumed and disclosed.
8. Click Get top 3 recommendations.
Caveat: community-maintained data, wide spreads possible. Treat as research/backtest data, not execution-grade.

Workflow D - MarketData delayed/historical
Use as fallback / cleaner hosted data.
1. Put MARKETDATA_TOKEN in local .env.
2. For delayed/current: leave Historical entry date blank, click Load MarketData delayed / historical.
3. For historical: pick entry date, click same button.
4. Click Get top 3 recommendations.

Workflow E - Backtest entry to exit
Goal: check what recommendation would have been on entry date, then mark it on exit date.
1. Enter ticker, view, horizon, target, max loss, IV percentile as of entry date, risk.
   Important: IV percentile/target/view must be what you knew then, not today, otherwise lookahead bias.
2. Pick Historical entry date.
3. Pick Backtest exit date after entry date.
4. Set fee per contract per leg, e.g. 0.65.
5. Choose Backtest source:
   DoltHub free EOD = default, no token
   MarketData = token, fallback
6. Click Backtest entry -> exit.
7. System loads entry-date chain only, runs C++ recommendation, then loads exit-date chain for same expiry.
8. Exit value uses exit chain mid for each leg, or intrinsic value if exit is after expiry where supported.
9. Output shows entry spot, exit spot, expiry, top 3, PnL, return on max loss, legs and exit marks.
Caveats: EOD only, mid-price fills optimistic, slippage not included unless you add fees/spread haircut later, DoltHub liquidity assumed.

What C++ engine does internally
1. Validate chain quotes:
   bid > 0, ask > bid, expiry > 0, spread <= 20% of mid, open interest >= 100, and volume >= 50 or open interest >= 1000.
   Low-volume rows can pass with warning if open interest is deep.
2. Enrich Greeks if needed:
   If delta/gamma/vega/theta are zero and IV > 0, calculate Black-Scholes Greeks in C++.
3. Generate candidates by view:
   Bullish: long calls, bull call spreads
   Bearish: long puts, bear put spreads
   Big move: long straddles/strangles
   Range: iron condors
4. Compute expiry payoff over spot grid.
5. Compute max loss, max profit, breakevens, target profit and -20% to +20% expiry scenarios.
6. Size contracts:
   contracts = floor(max loss budget / max loss per structure)
   Reject if contracts < 1.
7. Score 0-100:
   Payoff/risk and target profit: 25
   Breakeven distance vs expected move: 20
   IV fit: 15
   Liquidity: 15
   Greeks fit: 15
   Theta/cost: 10
   Expiry mismatch penalty if expiry is before horizon or too far after horizon.
8. Deduplicate similar structures, return top 3.

How to read output
- Score: relative ranking only, not probability of profit.
- Contracts: sized from max-loss budget.
- Net debit: cost per structure before contracts/fees.
- Max loss: worst expiry loss for sized position.
- Max profit: capped for spreads/condor, unlimited for long call/straddle upside.
- Breakeven: underlying price needed at expiry.
- Target profit: expiry profit if spot reaches your target.
- Scenarios: expiry profit at -20%, -10%, spot, +10%, +20% type levels shown in UI.
- Greeks: position delta/gamma/vega/theta after contracts.
- Reasons: why engine liked it.
- Warnings: low volume, limit order, IV/event/theta risks.

Example workflow
NVDA bullish, spot 180, horizon 30, target 198, max loss 1000, IV percentile 80, balanced.
High IV percentile means long call premium is expensive, so bull call spread often ranks above long call.
Engine may recommend Buy 180 Call / Sell 200 Call, 1 contract, max loss about debit, breakeven above spot, profit if NVDA moves toward target before theta/IV crush hurts.

Current limitations
- Scanner mode not built yet: system does not yet scan watchlist activity for recommended buys.
- Hedge Advisor mode not built yet: after entry, delta/gamma/vega/theta hedge recommendations are planned next.
- IV percentile is manual; not yet calculated from history.
- Earnings/event calendar not integrated.
- Backtest is single entry/exit, not rolling multi-day strategy simulation.
- No slippage model beyond fees; mid-price marking is optimistic.
- DoltHub data quality/licence must be checked before public/commercial use.

Recommended next workflow to build
Scanner discovers -> Analyzer confirms -> Hedge Advisor manages Greeks.
1. Scanner: watchlist activity, IV percentile, volume/OI, breakout, liquidity.
2. Analyzer: current top-3 structure engine.
3. Hedge Advisor: position Greeks, delta band, gamma/vega/theta warnings, hedge quantity and scenario PnL.
