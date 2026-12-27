# Options Strategy Engine

Pure-quant C++20 Greeks-aware defined-risk options strategy ranking with historical and live benchmarking. No AI/ML/LLM, no order placement.
Ticker-first auto recommendation, Tiger live local chain, DoltHub free EOD chain (no token), and MarketData delayed/historical chain with date-filter backtest; Scanner after that.

## What it does
Input ticker only (optional max-loss budget/horizon/risk). Engine fetches underlying daily history
(trend, SMA20/50, RSI, realized vol) plus option chain (ATM IV, skew, put/call volume/OI where available),
decides bullish/bearish/big-move/range in C++, derives target and IV-percentile proxy, then generates
defined-risk candidates (long call/put, vertical spreads, straddle/strangle, iron condor), filters illiquid
and spread-expensive quotes, sizes contracts from max loss, scores payoff/breakeven/IV/liquidity/Greeks/theta/spread,
and returns top 3 with decision reasons, legs, breakevens, Greeks and warnings. Manual view/target/IV override remains secondary.

## Build and test (macOS)

Prerequisites: Xcode Command Line Tools, CMake and Python 3.11+.

```bash
xcode-select --install
brew install cmake python@3.12
git clone https://github.com/piyush-personalProject/options-strategy-engine.git
cd options-strategy-engine
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
./build/ore_tests
python3 -m venv .venv
source .venv/bin/activate
python -m pip install --upgrade pip
python -m pip install -r requirements.txt
python -m unittest discover -s tests -p 'test_*.py' -v
cp .env.example .env
python bridge/server.py
```

Open http://127.0.0.1:8765 in your browser. Stop the server with `Ctrl+C`.
Expected tests: `23/23 checks passed` and 5 Python adapter tests.

To update an existing Mac checkout:

```bash
cd options-strategy-engine
git pull
rm -rf build
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
./build/ore_tests
source .venv/bin/activate
python bridge/server.py
```

macOS notes:
- Use `python3`, not `python`, outside the virtual environment.
- Use `cp .env.example .env`, not the Windows `copy` command.
- Executables are `./build/ore_tests` and `./build/ore_cli`; there is no `.exe` or `build/Release/` folder with the default Makefile/Ninja generator.
- If CMake picks an old compiler, check `clang++ --version` and `cmake --version`, then delete `build/` and configure again.
- Tiger SDK is only needed for Tiger live data. Manual, DoltHub and MarketData flows use the Python standard library bridge.

## Build and test (Windows)
```powershell
cmake -S . -B build
cmake --build build --config Release
.\build\Release\ore_tests.exe
pip install -r requirements.txt
copy .env.example .env
python bridge\server.py
```
Open http://127.0.0.1:8765.

## Usage
- Recommend: enter ticker, click **Recommend from ticker**. Blank historical date uses live source; historical date uses DoltHub/MarketData chain plus underlying history up to that date only.
- DoltHub free EOD: pick a previous trading day, click **Load DoltHub free EOD**. No token. Public SQL API can take ~1 minute on first load per ticker/date, then local cache in `data/cache/dolthub/` is reused. Source is community-maintained; spot is inferred by put-call parity and volume/open interest are unavailable, so neutral liquidity is assumed.
- MarketData delayed: leave historical entry date blank, click **Load MarketData delayed / historical**.
- Benchmark returns: pick historical date/source (DoltHub default). Optional benchmark date: if provided, recommendation from historical date is marked on benchmark date; if blank, it is marked against live market data (Tiger default, MarketData delayed/current fallback). Shows spot move, days held, mid PnL and conservative PnL (entry ask/bid, exit long bid/short ask, plus fees).
Fill `.env` locally with Tiger developer ID/private key/account and/or `MARKETDATA_TOKEN`. Never commit `.env` or send the key in chat.
Tiger provider Greeks are deprecated/daily, so adapter loads live bid/ask/IV/volume/OI and C++ calculates Black-Scholes Greeks.

WSL/Linux: `./build/ore_tests`, then `python3 bridge/server.py`.

## Architecture
- `include/`, `src/` C++20 deterministic engine + CLI
- `ui/` HTML/CSS/vanilla JS manual Analyzer
- `bridge/` Python stdlib local bridge only; no recommendation logic
- `examples/manual.json` synthetic preset
- `bridge/tiger_adapter.py` read-only Tiger spot/expirations/chain adapter; credentials stay in local `.env`

v0.3 audit fixes: premarket volume=0 chains with deep open interest are no longer
filtered out (with a low-volume warning), the risk setting now changes desired
delta (35/45/55), scoring uses expiry profit at your target, range structures are
scored as short-gamma, and each recommendation shows target profit plus -20%..+20%
expiry scenarios. IV percentile is now derived as an IV-vs-realized-vol proxy in auto mode; manual override remains available.

Educational simulation only, not financial advice.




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
