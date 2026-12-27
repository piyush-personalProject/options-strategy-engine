# Options Strategy Engine

Pure-quant C++20 Greeks-aware defined-risk options strategy ranking with historical and live benchmarking. No AI/ML/LLM, no order placement.
Manual Analyzer, Tiger live local chain, DoltHub free EOD chain (no token), and MarketData delayed/historical chain with date-filter backtest; Scanner after that.

## What it does
Input ticker, spot, view, horizon, target, max-loss budget, IV percentile and a manual option chain.
The C++ engine generates defined-risk candidates (long call/put, vertical spreads, straddle/strangle, iron condor),
filters illiquid quotes, sizes contracts from max loss, scores payoff/breakeven/IV/liquidity/Greeks/theta,
and returns the top 3 with legs, breakevens, Greeks, reasons and warnings.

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
- Tiger: enter ticker, click **Load Tiger live chain**.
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
expiry scenarios. IV percentile remains a manual input even after a Tiger load.

Educational simulation only, not financial advice.
