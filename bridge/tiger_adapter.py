"""Tiger live option-chain adapter (read-only).

Credentials come from local environment/.env only. This module never places orders.
Tiger's provider Greeks are deprecated/daily in current docs, so the adapter sends
bid/ask/IV/volume/OI and zero Greeks; the C++ engine calculates Black-Scholes Greeks.
"""
from __future__ import annotations
import math, os
from datetime import date, datetime, timezone
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]

def load_dotenv(path: Path = ROOT / '.env') -> None:
    if not path.exists(): return
    for raw in path.read_text(encoding='utf-8').splitlines():
        line = raw.strip()
        if not line or line.startswith('#') or '=' not in line: continue
        key, value = line.split('=', 1)
        os.environ.setdefault(key.strip(), value.strip().strip('"').strip("'"))

def _env(*names: str) -> str:
    load_dotenv()
    for name in names:
        value = os.getenv(name, '').strip()
        if value: return value
    return ''

def configured() -> bool:
    return bool(_env('TIGEROPEN_TIGER_ID','TIGER_TIGER_ID') and _env('TIGEROPEN_PRIVATE_KEY','TIGER_PRIVATE_KEY','TIGER_API_SECRET','TIGER_API_KEY'))

def _private_key() -> str:
    raw = _env('TIGEROPEN_PRIVATE_KEY','TIGER_PRIVATE_KEY','TIGER_API_SECRET','TIGER_API_KEY')
    if not raw: return ''
    path = Path(raw).expanduser()
    pem = path.read_text(encoding='utf-8') if path.is_file() else raw.replace('\\n', '\n')
    for marker in ('-----BEGIN PRIVATE KEY-----','-----END PRIVATE KEY-----','-----BEGIN RSA PRIVATE KEY-----','-----END RSA PRIVATE KEY-----'):
        pem = pem.replace(marker, '')
    return ''.join(pem.split())

def _client():
    try:
        from tigeropen.quote.quote_client import QuoteClient
        from tigeropen.tiger_open_config import TigerOpenClientConfig
    except ImportError as exc:
        raise RuntimeError('Install Tiger SDK: pip install -r requirements.txt') from exc
    tiger_id = _env('TIGEROPEN_TIGER_ID','TIGER_TIGER_ID')
    private_key = _private_key()
    if not tiger_id or not private_key:
        raise RuntimeError('Set TIGEROPEN_TIGER_ID and TIGEROPEN_PRIVATE_KEY in local .env (never commit it)')
    config = TigerOpenClientConfig(enable_dynamic_domain=False)
    config.tiger_id = tiger_id
    config.private_key = private_key
    account = _env('TIGEROPEN_ACCOUNT','TIGER_ACCOUNT_NUMBER','TIGER_ACCOUNT')
    if account: config.account = account
    if _env('TIGER_ENVIRONMENT').upper() == 'SANDBOX':
        config.server_url = 'https://openapi-sandbox.tigerfintech.com/gateway'
    return QuoteClient(config)

def _records(data):
    if data is None: return []
    if hasattr(data, 'to_dict'):
        try: return data.to_dict('records')
        except Exception: pass
    if isinstance(data, dict): return [data]
    return [dict(x) if not isinstance(x, dict) else x for x in data]

def _num(row, *names, default=0.0):
    for name in names:
        value = row.get(name)
        try:
            if value is not None and not (isinstance(value,float) and math.isnan(value)): return float(value)
        except (TypeError, ValueError): pass
    return default

def choose_expiry(rows, horizon_days: int):
    today = date.today(); parsed=[]
    for row in rows:
        raw = str(row.get('date') or '')[:10]
        try: expiry = date.fromisoformat(raw)
        except ValueError: continue
        days = (expiry - today).days
        if days > 0: parsed.append((days, raw))
    if not parsed: raise RuntimeError('Tiger returned no future option expirations')
    preferred = [x for x in parsed if horizon_days + 7 <= x[0] <= horizon_days + 45]
    return min(preferred or [x for x in parsed if x[0] >= horizon_days] or parsed)

def normalize_chain(rows, spot: float, expiry_days: int, max_rows: int = 60):
    out=[]
    for row in rows:
        strike=_num(row,'strike'); bid=_num(row,'bid_price','bid'); ask=_num(row,'ask_price','ask')
        iv=_num(row,'implied_vol','impliedVol','iv')
        if strike<=0 or bid<=0 or ask<=bid or iv<=0: continue
        if spot>0 and abs(strike-spot)/spot>0.30: continue
        put_call=str(row.get('put_call') or row.get('type') or '').upper()
        out.append({
            'type':'put' if put_call.startswith('P') else 'call','expiryDays':expiry_days,'strike':strike,
            'bid':bid,'ask':ask,'delta':0,'gamma':0,'vega':0,'theta':0,'iv':iv,
            'volume':int(_num(row,'volume')),'openInterest':int(_num(row,'open_interest','openInterest')),
            'identifier':row.get('identifier',''),'mid':(bid+ask)/2,'lastTimestamp':int(_num(row,'last_timestamp','lastTimestamp'))})
    out.sort(key=lambda q:(abs(q['strike']-spot),q['type']))
    return sorted(out[:max_rows],key=lambda q:(q['strike'],q['type']))

def fetch_live_chain(ticker: str, horizon_days: int = 30, expiration: str | None = None):
    ticker=ticker.strip().upper()
    if not ticker: raise ValueError('ticker is required')
    client=_client()
    briefs=_records(client.get_stock_briefs(symbols=[ticker], include_hour_trading=True))
    if not briefs: raise RuntimeError(f'Tiger returned no quote for {ticker}')
    brief=briefs[0]
    spot=_num(brief,'latest_price','close','pre_close')
    if spot<=0: raise RuntimeError(f'Tiger quote for {ticker} has no usable spot price')
    if expiration:
        expiry=expiration; expiry_days=(date.fromisoformat(expiry)-date.today()).days
        if expiry_days < 0: raise ValueError('Expiration already passed')
    else:
        expirations=_records(client.get_option_expirations(symbols=[ticker], market='US'))
        expiry_days, expiry = choose_expiry(expirations, horizon_days)
    chain_rows=_records(client.get_option_chain(ticker, expiry, return_greek_value=False, market='US', timezone='America/New_York'))
    chain=normalize_chain(chain_rows, spot, expiry_days)
    if not chain: raise RuntimeError('Tiger chain had no liquid rows with bid/ask and IV near spot')
    latest_ms=int(_num(brief,'latest_time','latestTime'))
    return {'ticker':ticker,'spot':spot,'expiry':expiry,'expiryDays':expiry_days,'chain':chain,
            'source':'Tiger OpenAPI live local','delayMinutes':_num(brief,'delay'),
            'quoteTimestamp':datetime.fromtimestamp(latest_ms/1000,timezone.utc).isoformat() if latest_ms else None,
            'greeks':'Calculated in C++ Black-Scholes from Tiger IV'}
