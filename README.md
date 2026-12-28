# Options Strategy Engine

Pure-quant C++20 Greeks-aware defined-risk options strategy ranking with Scanner,
Analyzer, historical/live benchmarking, delta hedging, gamma rebalance,
vega/theta rules, hedge simulation and Hedge Advisor.

No AI/ML/LLM. No order placement. Educational simulation only, not financial advice.

## What this project does

Main workflow:

```text
Scanner discovers candidates
  -> Analyzer confirms one ticker and ranks top 3 option structures
  -> Benchmark checks historical recommendation against benchmark/live data
  -> Hedge simulation checks delta-hedged versus unhedged behaviour
  -> Hedge Advisor manages Greeks after entry
```

User does **not** need to provide view, target or IV percentile in the main workflow.
Enter ticker only. Engine reads underlying history and option-chain data, decides
Bullish / Bearish / Big Move / Range in C++, derives target and IV-percentile proxy,
then ranks defined-risk strategies.

Optional inputs:
- Max-loss budget, default $1,000
- Horizon, default 30 days
- Risk style: conservative / balanced / aggressive
- Historical date for historical recommendation, Scanner and benchmark
- Benchmark date for historical-to-historical return check
- Fee per contract per leg for benchmark

Manual view/target/IV override remains secondary for testing.

---

## macOS setup — step by step

### 1. Install prerequisites

Open Terminal on Mac and run:

```bash
xcode-select --install
brew install cmake python@3.12 git
```

Check versions:

```bash
clang++ --version
cmake --version
python3 --version
git --version
```

Expected:
- Apple clang with C++20 support
- CMake 3.20 or newer
- Python 3.11 or newer

### 2. Clone repository

```bash
git clone https://github.com/piyush-personalProject/options-strategy-engine.git
cd options-strategy-engine
```

### 3. Build C++ engine

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
```

Mac executables created:

```text
build/ore_cli
build/ore_tests
```

There is no `.exe` file on Mac and no `build/Release/` folder with the default
Makefile/Ninja generator.

### 4. Run C++ tests

```bash
./build/ore_tests
```

Expected:

```text
25/25 checks passed
```

### 5. Create Python virtual environment

```bash
python3 -m venv .venv
source .venv/bin/activate
python -m pip install --upgrade pip
python -m pip install -r requirements.txt
```

Notes:
- Use `python3` on Mac outside virtual environment.
- After `source .venv/bin/activate`, `python` points to virtual environment Python.
- Tiger SDK is installed from `requirements.txt`; it is only needed for Tiger live data.
- Manual, DoltHub and MarketData flows mainly use Python standard library bridge code.

### 6. Run Python tests

```bash
python -m unittest discover -s tests -p 'test_*.py' -v
```

Expected: 5 tests passed.

### 7. Create local config

```bash
cp .env.example .env
```

Use `cp` on Mac, not Windows `copy`.

Edit `.env` locally only if needed:

```text
TIGEROPEN_TIGER_ID=
TIGEROPEN_PRIVATE_KEY=
TIGEROPEN_ACCOUNT=
TIGER_ENVIRONMENT=PROD
MARKETDATA_TOKEN=
```

Security rules:
- Never commit `.env`.
- Never send Tiger private key or MarketData token in chat.
- Public demo should use manual, DoltHub or delayed data, not redistributed live exchange data.

### 8. Start application

```bash
source .venv/bin/activate
python bridge/server.py
```

Open browser:

```text
http://127.0.0.1:8765
```

Keep Terminal running while using UI. Stop server with `Ctrl+C`.

### 9. Update existing Mac checkout

```bash
cd options-strategy-engine
git pull
rm -rf build
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
./build/ore_tests
source .venv/bin/activate
python -m pip install -r requirements.txt
python bridge/server.py
```

---

## Feature 1 — Ticker-first Analyzer

### Purpose

Recommend top 3 defined-risk option strategies from ticker and option-chain data.

### Mac UI workflow

1. Start server: `python bridge/server.py`
2. Open `http://127.0.0.1:8765`
3. Enter ticker, for example `NVDA` or `AAPL`.
4. Leave Historical date blank for live/delayed recommendation.
5. Select Live benchmark source:
   - Tiger live: requires Tiger `.env` and US options data permission.
   - MarketData delayed/current: requires token for most tickers; AAPL demo may work without token.
6. Optional: change horizon, max-loss budget and risk.
7. Do not enter view, target or IV percentile. Those fields are manual override only.
8. Click **Recommend from ticker**.
9. Read engine decision first, then top 3 strategy cards.

### Data engine reads

Underlying daily history:
- 5-day return
- 20-day return
- Spot versus SMA20
- Spot versus SMA50
- RSI14
- 20-day realized volatility
- Volume ratio: recent volume versus 20-day average

Option chain:
- Spot
- Expiry after selected horizon
- Strike, bid, ask, mid
- IV
- Delta, gamma, vega, theta where source provides them
- Volume and open interest where source provides them
- ATM IV
- Put/call skew around 95% and 105% of spot
- Put/call volume ratio where available
- Put/call open-interest ratio where available

If provider Greeks are missing or deprecated, C++ calculates Black-Scholes Greeks from IV.

### Direction decision

C++ direction score combines:
- 20-day return
- SMA20 distance
- SMA50 distance
- RSI
- Put/call volume imbalance
- Put/call open-interest imbalance
- Skew penalty for expensive downside puts

View rules:
- Direction score >= +25: Bullish
- Direction score <= -25: Bearish
- Weak direction, IV below realized vol and high realized movement: Big Move
- Otherwise: Range

Confidence is heuristic, not calibrated probability:

```text
confidence = clamp(45 + abs(direction score) * 0.55, 45, 92)
```

### Target and IV proxy

Expected move:

```text
expected move % = ATM IV * sqrt(horizon days / 365)
```

Target:
- Bullish: spot × (1 + max(3%, expected move × 0.8))
- Bearish: spot × (1 - max(3%, expected move × 0.8))
- Big Move: spot × (1 + expected move)
- Range: spot

IV-percentile proxy:

```text
vol ratio = ATM IV / realized volatility
IV percentile proxy = clamp(50 + 45 * (vol ratio - 1), 5, 95)
```

This is a proxy, not true historical IV percentile.

### Strategy generation

- Bullish: Long Call, Bull Call Spread
- Bearish: Long Put, Bear Put Spread
- Big Move: Long Straddle, Long Strangle
- Range: Iron Condor

Filters:
- Bid > 0
- Ask > bid
- Expiry > 0
- Bid-ask spread <= 25% of mid
- Volume >= 50 or open interest >= 500
- Total half-spread cost <= 60% of max loss
- Contracts sized so max loss does not exceed budget
- Iron condor short strikes must be outside ±2.5% of spot and wings at least 1.5% wide

### Strategy score

Score is relative ranking, not probability of profit.

- Payoff and target profit: 25
- Breakeven versus expected move: 20
- IV fit: 15
- Liquidity: 15
- Delta/gamma fit: 15
- Theta and spread cost: 10

Output per strategy:
- Strategy name and score
- Contracts
- Net debit or credit structure details
- Max loss and max profit
- Breakevens
- Legs: buy/sell, strike, call/put, DTE, mid
- Greeks
- Delta hedge instruction
- Gamma rebalance band
- Vega/theta regime
- Reasons and warnings
- Target profit and expiry scenarios in manual/benchmark views where shown

---

## Feature 2 — Scanner / Recommended Buys

### Purpose

Scan watchlist activity and rank candidates worth analyzing. Activity score ranks
attention, not buy quality.

### Mac UI workflow

1. Start server and open UI.
2. Optional: set Historical date and Historical source for historical scan.
3. If Historical date is blank, Scanner uses Live benchmark source.
4. Enter watchlist tickers, maximum 20. Example:

```text
NVDA, AAPL, TSLA, AMD, SMCI, TQQQ, SOXL
```

5. Click **Scan watchlist**.
6. Wait for results. DoltHub historical first load per ticker/date can take about 1 minute, then cache is reused.
7. Read ranked candidates.
8. Click **Open in Analyzer** for the ticker to confirm.

### Activity Score

C++ Activity Score is 0–100:

- Direction strength: 30
- Absolute 5-day move: 20
- Volume ratio: 15
- Realized volatility: 15
- ATM IV: 10
- Put/call volume imbalance: 10

Each candidate shows:
- Activity Score
- Spot
- View and confidence
- Direction score
- ATM IV and expected move
- 5-day and 20-day return
- Volume ratio
- Realized volatility
- Put/call volume
- Top option structure and score
- Max loss for top structure

Example verified historical scan, 22 Dec 2026, DoltHub:
- NVDA: Activity 70.8, Bearish, Bear Put Spread
- AAPL: Activity 35.8, Range, Iron Condor

Limitation: earnings calendar is not included yet.

---

## Feature 3 — Data sources

### Manual chain

Use editable option-chain table and **Manual override: get top 3**.
Best for learning, unit-style checks and synthetic examples.
Preset is synthetic NVDA chain.

### Tiger live local

Button: **Load Tiger live chain**

- Read-only spot, expirations and option chain.
- Requires Tiger developer ID/private key/account in local `.env`.
- Requires Tiger US options data permission for live chain.
- Adapter loads bid/ask/IV/volume/open interest.
- Tiger provider Greeks are deprecated/daily, so C++ calculates Black-Scholes Greeks from IV.
- No order placement.

### DoltHub free EOD

Button: **Load DoltHub free EOD**

- No token or account.
- Historical end-of-day option chain.
- First load per ticker/date can take about 1 minute.
- Cache stored under `data/cache/dolthub/`.
- Community-maintained source; verify quality before public/commercial use.
- Spot inferred by put-call parity.
- Volume/open interest unavailable, so neutral liquidity is assumed and put/call flow is marked unavailable.

### MarketData delayed/historical

Button: **Load MarketData delayed / historical**

- Blank historical date: delayed/current chain by plan and entitlement.
- Historical date: end-of-day chain as of that date.
- Token goes in local `.env` as `MARKETDATA_TOKEN`.
- Do not send token in chat or commit it.

### Underlying history

Daily underlying history is fetched from Yahoo Finance chart endpoint and cached under
`data/cache/yahoo/`. It is unofficial. Historical signal uses only rows up to selected
historical date to avoid lookahead.

---

## Feature 4 — Benchmark returns

### Purpose

Check whether a historical recommendation would have made or lost money by a later
benchmark date or against live market data.

### Workflow A: Historical date to benchmark date

1. Enter ticker.
2. Select Historical date, for example 22 Dec 2026.
3. Select Benchmark date, for example 23 Dec 2026.
4. Select Historical source, normally DoltHub.
5. Optional: enter fee per contract per leg, for example `0.65`.
6. Click **Benchmark returns**.
7. Engine generates recommendation using historical date only.
8. Engine loads same expiry/strikes on benchmark date.
9. Engine marks every leg using benchmark-date chain.
10. Read decision, spot move, days held, Mid PnL, Conservative PnL and return on max loss.

### Workflow B: Historical date to live market

1. Enter ticker.
2. Select Historical date.
3. Leave Benchmark date blank.
4. Select Live benchmark source: Tiger live or MarketData delayed/current.
5. Click **Benchmark returns**.
6. Engine generates recommendation from historical date.
7. Engine marks same expiry/strikes against live/delayed chain.
8. Read whether recommendation would currently be profitable.

### Mid PnL versus Conservative PnL

Mid PnL:
- Entry and exit at midpoint.
- Optimistic.
- Useful for comparison, weak evidence of capturable profit.

Conservative PnL:
- Entry buy legs at ask, sell legs at bid.
- Exit long legs at bid, short legs at ask.
- Fees included.
- Better evidence of capturable profit.

Always judge backtest quality mainly by Conservative PnL.

---

## Feature 5 — Backtesting workflow to check the engine

Use this workflow to verify recommendations honestly. One ticker and one date is only
a sample, not proof.

### Step 1: Pick test universe before looking at results

Example watchlist:

```text
AAPL, NVDA, TSLA, AMD, SMCI, TQQQ, SOXL
```

Rules:
- Pick tickers before running.
- Do not remove losers after seeing results.
- Record data-source failures as failures/skips with reason.

### Step 2: Pick entry dates before looking at results

Example weekly entries:

```text
2026-11-02
2026-11-09
2026-11-16
2026-11-23
2026-11-30
2026-12-07
2026-12-14
2026-12-21
```

Use previous US trading days only. If date is weekend/holiday, use prior trading day
and record actual date used.

### Step 3: Fix parameters

Use same parameters for every run:

```text
Horizon: 30 days
Max loss budget: $1,000
Risk: balanced
Historical source: DoltHub
Fee: $0.65 per contract per leg
Benchmark holding period: 5 trading days or 10 trading days
```

Do not tune parameters per ticker after seeing PnL.

### Step 4: Run Scanner for entry date

1. Set Historical date to entry date.
2. Set Historical source to DoltHub.
3. Enter watchlist.
4. Click **Scan watchlist**.
5. Record top 3 activity tickers, view, confidence, activity score and top structure.

Check:
- Did Scanner use only entry-date data?
- Is activity score high because of real move/volume/vol, or only high IV?
- Is top structure defined-risk?

### Step 5: Run Analyzer for selected ticker

1. Click **Open in Analyzer** or enter ticker manually.
2. Keep Historical date as entry date.
3. Click **Recommend from ticker**.
4. Record decision view, confidence, direction score, ATM IV, expected move, IV proxy.
5. Record top strategy, legs, contracts, max loss, breakeven, Greeks, delta hedge, gamma band, vega/theta regime.

Check:
- View matches trend/chain evidence?
- Breakeven move is inside expected move?
- Max loss is within budget?
- Liquidity warnings are acceptable?
- Theta/vega regime fits IV proxy?

### Step 6: Benchmark to exit date

1. Keep Historical date as entry date.
2. Set Benchmark date to exit date, for example 5 trading days later.
3. Set fee per contract per leg.
4. Click **Benchmark returns**.
5. Record Mid PnL, Conservative PnL, return on max loss, spot move and days held.
6. Record hedge simulation Tight/Medium/Wide hedged PnL, unhedged PnL, trades, cost, worst day and daily sigma.

Check:
- Conservative PnL, not Mid PnL, decides win/loss.
- If Mid PnL positive but Conservative PnL negative, spread cost killed trade.
- If unhedged PnL large but hedged PnL near zero, directional move was removed by hedge.
- If hedged PnL negative while unhedged positive, theta/gamma/cost effect needs review.

### Step 7: Repeat across dates and tickers

Create a results table:

| Entry date | Ticker | Activity | View | Confidence | Strategy | Max loss | Mid PnL | Conservative PnL | Return on max loss | Notes |
|---|---|---:|---|---:|---|---:|---:|---:|---:|---|
| 2026-12-22 | AAPL | 35.8 | Range | 57% | Iron Condor |  |  |  |  | Example only |
| 2026-12-22 | NVDA | 70.8 | Bearish |  | Bear Put Spread |  |  |  |  | Example only |

### Step 8: Calculate cohort metrics

After at least 30 completed samples, calculate:
- Win rate using Conservative PnL > 0
- Average Conservative PnL
- Average return on max loss
- Median return on max loss
- Worst Conservative PnL
- Best Conservative PnL
- Average score of winners versus losers
- Average confidence of winners versus losers
- Average activity score of winners versus losers
- Results by view: Bullish / Bearish / Big Move / Range
- Results by strategy: Long Call, Bull Call Spread, Long Put, Bear Put Spread, Straddle/Strangle, Iron Condor
- Mid PnL minus Conservative PnL: spread-cost drag

Interpretation:
- High score should correlate with better Conservative PnL. If not, scoring weights need change.
- High confidence should correlate with better direction outcome. If not, direction score needs change.
- High activity should not automatically mean buy; it only ranks attention.
- Iron condor wins often but loses large is dangerous; check worst loss and average return.
- Long premium needs large move before theta; check holding-period sensitivity.

### Step 9: Avoid backtest mistakes

- No lookahead: entry decision must use only entry-date chain and underlying history up to entry date.
- No survivorship bias: do not delete failed tickers/dates.
- No parameter tuning on same sample used for final judgement.
- Use Conservative PnL for decisions.
- Include fees.
- Record skipped runs and data errors.
- DoltHub quotes can be wide/stale; compare important samples with MarketData if token available.
- Yahoo underlying history is unofficial.
- Hedge simulation is constant-IV Black-Scholes replay, not actual historical option fills.

### Quick backtest check you can run today

1. Historical date: `2026-12-22`
2. Benchmark date: `2026-12-23`
3. Historical source: DoltHub
4. Fee: `0.65`
5. Ticker: `AAPL`
6. Click **Benchmark returns**
7. Confirm decision is Range and top structure is Iron Condor.
8. Check Mid PnL, Conservative PnL and hedge simulation rows appear.
9. Repeat with `NVDA` and compare Scanner activity and benchmark result.

---

## Feature 6 — Delta hedge

Each recommendation shows share hedge instruction.

Formula:

```text
total delta = strategy delta × contracts
hedge shares = -round(total delta)
hedge notional = abs(hedge shares) × spot
residual delta = total delta + hedge shares
```

Examples:
- Delta +34 → Sell 34 shares.
- Delta -35 → Buy 35 shares.

Delta hedge reduces small spot-move directional exposure. It does not remove gamma,
vega, theta, gap, liquidity or assignment risk. No shares are traded by this app.

---

## Feature 7 — Gamma rebalance

Gamma estimates how fast delta changes when spot moves.

Formula:

```text
total gamma = strategy gamma × contracts
delta drift for 1% spot move = total gamma × spot × 1%
rebalance band = max(10 shares, abs(delta drift for 1% move))
```

UI message: rebalance share hedge when live delta drifts beyond ±band shares.

High-gamma warning:
- If 1% spot move changes delta by at least 25 shares, hedge becomes stale quickly.
- Risk is highest near expiry and at-the-money.

---

## Feature 8 — Vega/theta rules

Total vega and theta multiply per-structure Greeks by contracts.

Vega regime:
- Long vol: total vega > +$10 per volatility point
- Short vol: total vega < -$10 per volatility point
- Vol neutral: between -$10 and +$10

Theta regime:
- Paying theta: total theta < -$5/day
- Collecting theta: total theta > +$5/day
- Theta neutral: between -$5 and +$5/day

Rules:
- Low IV proxy favours long vega / long premium.
- High IV proxy favours spreads and short-vega structures such as iron condor.
- Long vega at high IV proxy: IV-crush warning.
- Short vega at low IV proxy: volatility-expansion warning.
- Collecting theta with short gamma: large moves can hurt.
- Paying theta: move must arrive before time decay dominates.

---

## Feature 9 — Hedge simulation

Benchmark flow replays daily underlying closes from historical entry date to benchmark
date, or latest close for live benchmark.

C++ simulation:
1. Reprice every option leg daily with Black-Scholes.
2. Hold IV constant.
3. Delta-hedge with shares.
4. Rebalance only when delta drift exceeds band.
5. Compare Tight, Medium and Wide bands.

Bands:
- Tight: 0.5× gamma rebalance band
- Medium: 1× gamma rebalance band
- Wide: 2× gamma rebalance band

Default hedge transaction cost: $0.01/share, including initial hedge and final unwind.

Output:
- Hedged PnL
- Unhedged PnL
- Hedge trades
- Hedge cost
- Worst daily PnL
- Daily PnL standard deviation

Interpretation:
- Tight band tracks delta closely but trades more and pays more cost.
- Wide band trades less but allows more directional drift.
- Long gamma can gain from rebalancing in choppy moves, but pays theta.
- Short gamma collects theta but can lose when spot moves fast.

Limitation: constant-IV model replay, not actual historical option fills.

---

## Feature 10 — Hedge Advisor for existing position

### Purpose

Manage Greeks after entry or for an existing options portfolio.

### Mac UI workflow

1. Start server and open UI.
2. Go to **Hedge Advisor — existing position**.
3. Enter spot.
4. Enter current portfolio Greeks:
   - Delta in shares
   - Gamma per $1 spot move
   - Vega in $ per volatility point
   - Theta in $ per day
5. Enter limits:
   - Delta band
   - Vega limit
   - Theta limit
   - Transaction cost bps
6. Click **Get hedge advice**.
7. Read ranked actions.

### Ranked actions

- Sell/Buy shares delta hedge if delta outside band.
- Reduce gamma / tighten rebalance band if 1% spot move changes delta by at least 25 shares.
- Sell/Buy options to reduce vega if vega above limit. Quantity is approximate contracts at $20 vega each.
- Roll/close or reduce theta bleed if theta below negative limit.
- Do nothing if delta, gamma drift, vega and theta are within limits.

Each action shows:
- Quantity and unit
- Reason
- Severity multiple
- Estimated share-hedge cost where applicable
- Greeks before and after
- Scenario PnL at spot -5%, -2%, +2%, +5% using delta/gamma approximation

Example:
- Spot 100, delta 420, gamma 18, vega 950, theta -310
- Delta band 100, vega limit 700, theta limit 250, cost 5 bps
- Advice #1: Sell 420 shares, estimated cost $21, delta 420 → 0
- Advice #2: Sell options / reduce long vega, approx 13 contracts
- Advice #3: Roll/close, reduce position 19.4% to reach theta limit

---

## Architecture

```text
ui/index.html
  Browser UI: Scanner, Analyzer, Benchmark, Hedge Advisor

bridge/server.py
  Local Python standard-library HTTP bridge
  Serves UI, calls C++ CLI, returns JSON
  No recommendation logic in Python

bridge/market_signal.py
  Underlying daily history and signal inputs
  Historical path for hedge simulation

bridge/tiger_adapter.py
  Read-only Tiger live spot/expirations/chain adapter

bridge/dolthub_adapter.py
  DoltHub free historical EOD chain adapter with local cache

bridge/delayed_adapter.py
  MarketData delayed/current and historical chain adapter

include/engine.hpp
src/engine.cpp
  C++20 deterministic engine:
  auto decision, activity score, strategy generation, scoring,
  Greeks, delta hedge, gamma band, vega/theta regimes,
  hedge simulation, Hedge Advisor

src/main.cpp
  C++ CLI JSON stdin/stdout interface used by bridge

tests/test_engine.cpp
  C++ checks

tests/test_*.py
  Python adapter/signal tests

examples/manual.json
  Synthetic manual example

docs/WORKFLOW.md
  Step-by-step workflow document
```

Design rule: recommendation and Greeks logic stays in C++. Python is integration glue.

---

## Windows quick start

```powershell
cmake -S . -B build
cmake --build build --config Release
.\build\Release\ore_tests.exe
pip install -r requirements.txt
copy .env.example .env
python bridge\server.py
```

Open `http://127.0.0.1:8765`.

---

## Troubleshooting on Mac

### `cmake: command not found`

```bash
brew install cmake
```

### `python: command not found`

Use `python3`, or activate virtual environment:

```bash
source .venv/bin/activate
python bridge/server.py
```

### Build first / executable missing

```bash
rm -rf build
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
./build/ore_tests
```

### Port already in use

Another server is already running on port 8765. Stop it with `Ctrl+C` in its Terminal,
or close that Terminal session, then restart:

```bash
python bridge/server.py
```

### Tiger error about `.env`

Add Tiger credentials locally in `.env`, or use DoltHub/MarketData/manual mode.
Do not send private key in chat.

### DoltHub slow

First load per ticker/date can take about 1 minute. Repeat load uses local cache.
Scanner with many historical tickers can be slow first time.

### No recommendation

Contracts failed liquidity, spread-cost or max-loss filters. Try:
- Increase max-loss budget
- Choose another ticker/date
- Use MarketData/Tiger chain if DoltHub quotes are too wide
- Check expiry/horizon

### Browser shows old UI

Hard refresh browser, or stop server with `Ctrl+C`, restart server, reopen
`http://127.0.0.1:8765`.

---

## Limitations

- Pure quant rules, no AI.
- Direction signal and activity score are deterministic heuristics and must be cohort-benchmarked before trusting them.
- IV percentile is proxy from IV versus realized volatility, not full historical IV percentile.
- DoltHub has no volume/open interest, so put/call flow is unavailable there.
- Yahoo underlying history is unofficial.
- Earnings calendar not included yet.
- Hedge simulation holds IV constant and is not actual historical option fills.
- Backtest is single entry/exit unless user repeats workflow across cohort.
- Score and confidence are not probabilities.
- Educational simulation only, not financial advice, no order placement.

## Tests

Mac:

```bash
./build/ore_tests
python -m unittest discover -s tests -p 'test_*.py' -v
```

Expected:
- C++: `25/25 checks passed`
- Python: 5 tests passed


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

## Cohort benchmark

Step 4b repeats the same frozen #1 recommendation over tickers × weekly entry dates and marks each sample after a fixed holding window in trading days. Entry recommendation uses only entry-date EOD chain plus underlying history up to entry date. Benchmark marks use same expiry/strikes on benchmark EOD chain. Headline result is Conservative PnL: entry buys at ask/sells at bid, exit long legs at bid/short legs at ask, minus fees. Mid PnL is shown only for comparison.

Default proposed first run: AAPL, NVDA, MSFT, AMZN, META, GOOGL, TSLA, AMD, SPY, QQQ × 12 weekly entry dates, +5 trading days. DoltHub first load per ticker/date can take about 1 minute, then cached, so start small to verify before full cohort.

Report includes samples, skipped count/reasons, conservative win rate, average/median/worst Conservative PnL, score-bucket calibration, and breakdown by view/strategy. Limits: EOD marks not intraday fills, DoltHub community data with volume/OI unavailable, past cohort does not prove future profit, heuristic confidence is not win probability.
