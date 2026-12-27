"""MarketData.app delayed/historical option-chain adapter.

No date: current chain, delayed or real-time depending on plan/OPRA entitlement.
With date: end-of-day historical chain as of that trading day, for backtesting.
Token stays in local .env as MARKETDATA_TOKEN. AAPL demo may work without a token.
"""
from __future__ import annotations
import json, math, os, urllib.error, urllib.parse, urllib.request
from datetime import date, datetime, timezone
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
BASE='https://api.marketdata.app/v1'

def load_dotenv():
    path=ROOT/'.env'
    if not path.exists(): return
    for raw in path.read_text(encoding='utf-8').splitlines():
        if '=' in raw and not raw.strip().startswith('#'):
            k,v=raw.split('=',1); os.environ.setdefault(k.strip(),v.strip().strip('"').strip("'"))
def token():
    load_dotenv(); return os.getenv('MARKETDATA_TOKEN','').strip()
def configured(): return bool(token())
def _get(path, params):
    url=BASE+path+'?'+urllib.parse.urlencode({k:v for k,v in params.items() if v not in (None,'')})
    headers={'Accept':'application/json'}
    if token(): headers['Authorization']='Bearer '+token()
    req=urllib.request.Request(url,headers=headers)
    try:
        with urllib.request.urlopen(req,timeout=20) as r: return json.loads(r.read())
    except urllib.error.HTTPError as e:
        body=e.read().decode('utf-8','ignore')[:300]
        raise RuntimeError(f'MarketData API {e.code}: {body or e.reason}. Check MARKETDATA_TOKEN/plan.') from e
    except urllib.error.URLError as e:
        raise RuntimeError(f'MarketData API unreachable: {e.reason}') from e

def _rows(payload):
    if not isinstance(payload,dict): raise RuntimeError('Unexpected MarketData response')
    status=payload.get('s')
    if status=='no_data': return []
    if status not in (None,'ok'):
        raise RuntimeError(f"MarketData error: {payload.get('errmsg') or status}")
    cols={k:v for k,v in payload.items() if isinstance(v,list)}
    n=max((len(v) for v in cols.values()),default=0)
    return [{k:(v[i] if i<len(v) else None) for k,v in cols.items()} for i in range(n)]
def _num(row,*names,default=0.0):
    for name in names:
        v=row.get(name)
        try:
            if v is not None and not (isinstance(v,float) and math.isnan(v)): return float(v)
        except (TypeError,ValueError): pass
    return default

def normalize(payload, as_of=None, max_rows=80):
    rows=_rows(payload); out=[]; spot=0.0; expiry=None
    for row in rows:
        spot=max(spot,_num(row,'underlyingPrice'))
    for row in rows:
        strike=_num(row,'strike'); bid=_num(row,'bid'); ask=_num(row,'ask'); iv=_num(row,'iv')
        if strike<=0 or bid<=0 or ask<=bid or iv<=0: continue
        if spot>0 and abs(strike-spot)/spot>0.30: continue
        exp_ts=_num(row,'expiration')
        exp_date=datetime.fromtimestamp(exp_ts,timezone.utc).date().isoformat() if exp_ts else None
        expiry=expiry or exp_date
        out.append({'type':str(row.get('side') or 'call').lower(),'expiryDays':int(_num(row,'dte')),
            'strike':strike,'bid':bid,'ask':ask,'delta':_num(row,'delta'),'gamma':_num(row,'gamma'),
            'vega':_num(row,'vega'),'theta':_num(row,'theta'),'iv':iv,
            'volume':int(_num(row,'volume')),'openInterest':int(_num(row,'openInterest')),
            'identifier':row.get('optionSymbol',''),'expiration':exp_date,'mid':_num(row,'mid',default=(bid+ask)/2)})
    out.sort(key=lambda q:(abs(q['strike']-spot),q['type']))
    chain=sorted(out[:max_rows],key=lambda q:(q['strike'],q['type']))
    return {'spot':spot,'expiry':expiry,'expiryDays':chain[0]['expiryDays'] if chain else None,'chain':chain,
            'asOf':as_of,'source':'MarketData.app historical EOD' if as_of else 'MarketData.app delayed/current by plan'}

def fetch_chain(ticker,horizon_days=30,as_of=None,expiration=None):
    ticker=ticker.strip().upper()
    if as_of:
        d=date.fromisoformat(as_of)
        if d>=date.today(): raise ValueError('Historical date must be before today')
    params={'dte':max(int(horizon_days)+14,30),'strikeLimit':25,'side':'both',
            'columns':'optionSymbol,underlying,expiration,side,strike,dte,updated,bid,ask,mid,openInterest,volume,underlyingPrice,iv,delta,gamma,theta,vega'}
    if as_of: params['date']=as_of
    if expiration:
        params.pop('dte',None); params['expiration']=expiration
    result=normalize(_get(f'/options/chain/{urllib.parse.quote(ticker)}/',params),as_of=as_of)
    if not result['chain']: raise RuntimeError('No usable delayed/historical chain rows; try another trading day/ticker or check plan')
    result['ticker']=ticker
    return result

def fetch_stock_close(ticker,as_of):
    payload=_get(f'/stocks/candles/D/{urllib.parse.quote(ticker.upper())}/',{'from':as_of,'to':as_of})
    rows=_rows(payload)
    if not rows: raise RuntimeError('No underlying close for exit date')
    return _num(rows[-1],'c','close')
