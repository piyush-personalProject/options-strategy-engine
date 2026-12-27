# Options Strategy Engine — Step-by-Step Workflow

## Core idea

User input is ticker first. User does not need to provide view, target or IV percentile.
Engine reads underlying price history and option-chain data, decides the market view,
then recommends defined-risk option strategies.

Optional inputs only:
- Max-loss budget, default $1,000
- Horizon, default 30 days
- Risk style, default Balanced
- Historical date, only for historical recommendation/benchmark
- Benchmark date, optional

## Part 1 — One-time Mac setup

1. Open Terminal.
2. Install Apple compiler tools:
   `xcode-select --install`
3. Install CMake and Python:
   `brew install cmake python@3.12`
4. Clone repo:
   `git clone https://github.com/piyush-personalProject/options-strategy-engine.git`
5. Enter project:
   `cd options-strategy-engine`
6. Configure C++ build:
   `cmake -S . -B build -DCMAKE_BUILD_TYPE=Release`
7. Build:
   `cmake --build build -j`
8. Run C++ tests:
   `./build/ore_tests`
   Expected: `25/25 checks passed`
9. Create Python environment:
   `python3 -m venv .venv`
10. Activate it:
    `source .venv/bin/activate`
11. Install Python packages:
    `python -m pip install --upgrade pip`
    `python -m pip install -r requirements.txt`
12. Run Python tests:
    `python -m unittest discover -s tests -p 'test_*.py' -v`
    Expected: 5 tests passed.
13. Create local config:
    `cp .env.example .env`
14. If using Tiger live data, edit `.env` locally and add Tiger developer ID,
    private key and account. Never commit `.env` or send private key in chat.
15. If using MarketData.app, add `MARKETDATA_TOKEN` to `.env`.

## Part 2 — Start application every time

1. Open Terminal.
2. Go to project:
   `cd options-strategy-engine`
3. Activate Python environment:
   `source .venv/bin/activate`
4. Start local server:
   `python bridge/server.py`
5. Open browser:
   `http://127.0.0.1:8765`
6. Keep Terminal running while using UI.
7. Stop server with `Ctrl+C`.

## Part 3 — Live recommendation workflow

1. Enter ticker, for example `NVDA` or `AAPL`.
2. Leave Historical date blank.
3. Select Live benchmark source:
   - Tiger live: real local Tiger chain, requires `.env` and data permission.
   - MarketData delayed/current: requires token for most tickers; AAPL demo may work without token.
4. Optional: change max-loss budget, horizon or risk.
5. Do not enter view, target or IV percentile. Those are manual override only.
6. Click **Recommend from ticker**.
7. Engine fetches underlying daily history.
8. Engine calculates:
   - 5-day and 20-day return
   - Spot versus SMA20 and SMA50
   - RSI14
   - 20-day realized volatility
   - Volume ratio
9. Engine fetches option chain for expiry after selected horizon.
10. Engine calculates option-chain metrics:
    - ATM implied volatility
    - Put/call skew
    - Put/call volume ratio, where source provides it
    - Put/call open-interest ratio, where source provides it
    - Expected move from ATM IV and horizon
    - IV-percentile proxy from ATM IV versus realized volatility
11. C++ direction score combines trend, RSI, skew and put/call flow.
12. C++ decides one view:
    - Direction score >= +25: Bullish
    - Direction score <= -25: Bearish
    - Weak direction, IV below realized vol and high realized movement: Big Move
    - Otherwise: Range
13. C++ derives target from spot and expected move.
14. C++ generates strategy candidates:
    - Bullish: Long Call, Bull Call Spread
    - Bearish: Long Put, Bear Put Spread
    - Big Move: Long Straddle, Long Strangle
    - Range: Iron Condor
15. C++ rejects illiquid or spread-expensive contracts.
16. C++ sizes contracts so maximum loss does not exceed budget.
17. C++ scores candidates out of 100:
    - Payoff and target profit: 25
    - Breakeven versus expected move: 20
    - IV fit: 15
    - Liquidity: 15
    - Delta/gamma fit: 15
    - Theta and spread cost: 10
18. UI shows engine decision first, then top 3 strategies.
19. Read decision reasons before strategy. If confidence is low, treat recommendation as weak.
20. Check legs, expiry, breakeven, max loss, Greeks and warnings.
21. No order is placed by this application.

## Part 4 — Historical recommendation workflow

1. Enter ticker.
2. Select Historical date. Use a previous US trading day.
3. Select Historical source:
   - DoltHub free EOD: no token, first load per ticker/date can take about 1 minute, then cached.
   - MarketData historical: token/plan may be required.
4. Leave Benchmark date blank if only generating historical recommendation.
5. Click **Recommend from ticker**.
6. Engine loads option chain as of historical date.
7. Engine loads underlying history only up to historical date. Future prices are excluded.
8. Engine decides view using only information available on that date.
9. UI shows historical decision and top 3 strategies.

## Part 5 — Benchmark workflow

### A. Historical date to benchmark date

1. Enter ticker.
2. Select Historical date, for example 22 Dec 2026.
3. Select Benchmark date, for example 23 Dec 2026.
4. Select Historical source, normally DoltHub.
5. Optional: enter fee per contract per leg.
6. Click **Benchmark returns**.
7. Engine generates recommendation using historical date only.
8. Engine loads same expiry/strikes on benchmark date.
9. Engine marks every leg using benchmark-date chain.
10. UI shows:
    - Engine decision
    - Entry spot to benchmark spot
    - Days held
    - Mid PnL
    - Conservative PnL
    - Return on max loss

### B. Historical date to live market

1. Enter ticker.
2. Select Historical date.
3. Leave Benchmark date blank.
4. Select Live benchmark source: Tiger live or MarketData delayed/current.
5. Click **Benchmark returns**.
6. Engine generates recommendation from historical date.
7. Engine marks same expiry/strikes against live/delayed chain.
8. UI shows whether recommendation would currently be profitable.

### Mid PnL versus conservative PnL

- Mid PnL assumes entry and exit at midpoint. Optimistic.
- Conservative PnL assumes:
  - Buy entry leg at ask
  - Sell entry leg at bid
  - Sell long exit leg at bid
  - Buy back short exit leg at ask
  - Fees included
- Conservative PnL is better evidence of capturable profit.

## Part 6 — Example

Ticker: AAPL
Historical date: 22 Dec 2026
Source: DoltHub

Engine observed:
- 20-day return: -2.2%
- Spot versus SMA20: -0.9%
- Spot versus SMA50: -1.2%
- RSI: 42
- ATM IV: 23.6%
- Realized volatility: 20.9%
- Skew: 4.2 volatility points
- Direction score: -21

Decision: Range, 57% confidence.
Reason: weak bearish trend, not strong enough for Bearish view.
Strategy family: Iron Condor.

Benchmark date 23 Dec 2026 then marks that Iron Condor on next day chain.

## Part 7 — Update existing Mac checkout

1. `cd options-strategy-engine`
2. `git pull`
3. `rm -rf build`
4. `cmake -S . -B build -DCMAKE_BUILD_TYPE=Release`
5. `cmake --build build -j`
6. `./build/ore_tests`
7. `source .venv/bin/activate`
8. `python bridge/server.py`
9. Open `http://127.0.0.1:8765`

## Troubleshooting

- `cmake: command not found`: run `brew install cmake`.
- `python: command not found`: use `python3`, or activate `.venv`.
- `Build first`: C++ executable missing; rebuild with CMake commands above.
- Tiger error about `.env`: add Tiger credentials locally or select MarketData/DoltHub.
- DoltHub slow: first ticker/date load can take about 1 minute; repeat load uses cache.
- No recommendation: contracts failed liquidity, spread-cost or max-loss filters; increase budget or choose another date/ticker.
- Port already in use: another server is running; stop it with `Ctrl+C` in its Terminal.

## Limitations

- Pure quant rules, no AI.
- Direction signal is deterministic and must be cohort-benchmarked before trusting it.
- IV percentile is a proxy from IV versus realized volatility, not full historical IV percentile.
- DoltHub has no volume/open interest, so put/call flow is unavailable there.
- Yahoo underlying history is unofficial.
- Educational simulation only, not financial advice, no order placement.




## Delta hedge (Phase 1)

Each recommendation shows a delta-hedge instruction. Total strategy delta is
per-structure delta multiplied by contracts. Hedge shares are
`-round(total delta)`: positive delta means sell shares, negative delta means
buy shares. UI also shows hedge notional (`abs(hedge shares) x spot`) and
residual delta after rounding. This is an instruction only; no shares are traded.
Hedge simulation is a later phase.


## Gamma rebalance (Phase 2)

Gamma estimates how fast delta changes when spot moves. Total gamma is
per-structure gamma multiplied by contracts. Delta drift for a 1% spot move is
`total gamma x spot x 1%`. Rebalance band is
`max(10 shares, abs(delta drift for 1% move))`. UI tells user to rebalance the
share hedge when live delta drifts beyond that band. If a 1% move changes delta
by at least 25 shares, engine warns high gamma: hedge becomes stale quickly,
especially near expiry or at-the-money.


## Vega/theta rules (Phase 3)

Total vega and theta multiply per-structure Greeks by contracts. Vega regime:
long vol above +$10/vol point, short vol below -$10/vol point, otherwise vol
neutral. Theta regime: paying theta below -$5/day, collecting theta above
+$5/day, otherwise theta neutral. Low IV proxy favours long vega/long premium;
high IV proxy favours spreads and short-vega structures such as iron condor.
Engine warns long vega at high IV proxy (IV-crush risk), short vega at low IV
proxy (vol-expansion risk), and explains paying theta versus collecting theta
with short-gamma risk.


## Hedge simulation (Phase 4)

Benchmark flow now replays daily underlying closes from historical entry date to
benchmark date, or to latest close for live benchmark. C++ reprices each option
leg with Black-Scholes at each close, holding IV constant, and delta-hedges with
shares under Tight (0.5x), Medium (1x) and Wide (2x) gamma rebalance bands.
Default hedge transaction cost is $0.01/share including initial hedge and final
unwind. Output per strategy: hedged PnL, unhedged PnL, trades, hedge cost,
worst daily PnL and daily PnL standard deviation. This shows gamma scalping
versus theta paid and the cost of tighter rebalancing. It is a model replay,
not actual historical option fills.


## Hedge Advisor (Phase 5)

Existing-position mode accepts current spot and portfolio Greeks: delta in
shares, gamma per $1, vega $/vol point, theta $/day, plus delta band, vega
limit, theta limit and transaction-cost bps. C++ returns ranked actions:
delta hedge shares outside band, reduce gamma/tighten rebalance when 1% spot
move changes delta by at least 25 shares, reduce long/short vega above limit
(approx contracts at $20 vega each), roll/close or reduce theta bleed above
limit, or do nothing within limits. Each action shows quantity, reason,
severity, estimated share-hedge cost, Greeks before/after and scenario PnL at
spot -5%, -2%, +2%, +5% using delta/gamma approximation.


## Scanner

Scanner accepts up to 20 watchlist tickers. For each ticker it runs the same
ticker-first auto decision and top-structure ranking, using historical
date/source if set or live source otherwise. C++ activity score (0-100) combines
direction strength (30), absolute 5-day move (20), volume ratio (15), realized
volatility (15), ATM IV (10) and put/call volume imbalance (10). Results are
ranked by activity score with view, confidence, expected move, signal metrics
and top structure. Activity is attention, not buy quality; click Open in
Analyzer to confirm. Earnings calendar is not included yet. DoltHub historical
scan can be slow on first load per ticker/date, then cached.


## UI order and exact strategy details

UI order is Scanner — Recommended Buys first, then Analyzer, Benchmark returns,
Hedge Advisor, and manual override secondary. Scanner/Analyzer/Benchmark cards show
exact strategy taxonomy, legs, Greeks, delta-hedge overlay, score legend, direction
components, activity components and strategy-score breakup (payoff /25, breakeven
/20, IV fit /15, liquidity /15, Greeks fit /15, cost/theta /10).

Exact entry structures (7): Trend-following bullish defined-risk Long Call and Bull
Call Spread; Trend-following bearish defined-risk Long Put and Bear Put Spread;
Long-volatility defined-risk Long Straddle and Long Strangle; Range-bound
short-volatility defined-risk Iron Condor. Delta hedge, gamma rebalance, vega/theta
rules, hedge simulation and Hedge Advisor are separate Greeks/risk overlays.
