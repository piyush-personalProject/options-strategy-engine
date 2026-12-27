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
Expected tests: `17/17 checks passed` and 5 Python adapter tests.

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


## Greeks and delta-hedging logic

- Delta: share-equivalent directional exposure. A strategy delta of +42 means it behaves like long 42 shares for a small spot move. Delta hedge is opposite: sell 42 shares. Delta of -35 means buy 35 shares.
- Hedge shares = `-round(strategy delta)`. Hedge notional = `abs(hedge shares) x spot`.
- Gamma: how fast delta changes per $1 spot move. Rebalance band shown in UI is `max(10 shares, abs(gamma) x spot x 1%)`, the approximate delta drift from a 1% spot move. High gamma means hedge becomes stale quickly.
- Vega: PnL change per 1 volatility point. Long call/put/straddle/strangle usually long vega; vertical spreads lower vega; iron condor short vega.
- Theta: PnL change per day. Long premium usually pays theta; iron condor collects theta but carries short-gamma risk.
- Strategy selection: Bullish uses long call/bull call spread, Bearish uses long put/bear put spread, Big Move uses straddle/strangle, Range uses iron condor. High IV proxy favours spreads/condor over outright long premium; low IV proxy favours long premium.
- Delta hedging is shown as a hedge instruction for each recommendation. It is not automatically executed and it does not remove gamma, vega, theta, gap or liquidity risk.
