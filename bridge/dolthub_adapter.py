"""DoltHub free EOD option-chain adapter (community post-no-preference/options).

No token/account. Public SQL API can be slow, so responses are cached locally.
Source has bid/ask/IV/Greeks but no volume/open interest/underlying spot:
spot is inferred by put-call parity; liquidity fields are neutral placeholders
and must be disclosed as assumed, not observed.
"""
from __future__ import annotations
import json, re, statistics, urllib.error, urllib.parse, urllib.request
from datetime import date
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
BASE='https://www.dolthub.com/api/v1alpha1/post-no-preference/options/master'
CACHE=ROOT/'data'/'cache'/'dolthub'

def _query(sql, timeout=90):
    url=BASE+'?'+urllib.parse.urlencode({'q':sql})
    try:
        with urllib.request.urlopen(url,timeout=timeout) as r:
            payload=json.loads(r.read())
    except (urllib.error.URLError,TimeoutError) as e:
        raise RuntimeError(f'DoltHub API slow/unreachable: {e}. Retry; cached dates load instantly.') from e
    if payload.get('query_execution_status')!='Success':
        raise RuntimeError(f"DoltHub query failed: {payload.get('query_execution_message')}")
    return payload.get('rows') or []

def _occ(ticker, expiry, typ, strike):
    y,m,d=expiry.split('-')
    return f"{ticker}{y[2:]}{m}{d}{'C' if typ=='call' else 'P'}{int(round(strike*1000)):08d}"

def infer_spot(rows):
    pairs={}
    for r in rows:
        pairs.setdefault(float(r['strike']),{})[str(r['call_put']).lower()]=(float(r['bid'])+float(r['ask']))/2
    estimates=[k+v['call']-v['put'] for k,v in pairs.items() if 'call' in v and 'put' in v]
    if not estimates: raise RuntimeError('Cannot infer underlying spot from DoltHub chain')
    # Median is robust; restrict to middle half by strike to reduce deep ITM/OTM quote noise.
    estimates.sort(); n=len(estimates)
    core=estimates[n//4:max(n//4+1,3*n//4)] if n>=8 else estimates
    return statistics.median(core)

def normalize(rows,ticker,as_of,horizon_days=30,expiration=None,max_rows=80):
    if not rows: raise RuntimeError('No DoltHub rows for ticker/date; try another trading day')
    expirations=sorted({r['expiration'] for r in rows})
    entry=date.fromisoformat(as_of)
    if expiration:
        chosen=expiration
    else:
        dated=[(date.fromisoformat(e),e) for e in expirations]
        preferred=[e for d,e in dated if horizon_days+7 <= (d-entry).days <= horizon_days+45]
        after=[e for d,e in dated if (d-entry).days>=horizon_days]
        chosen=(preferred or after or expirations)[0]
    selected=[r for r in rows if r['expiration']==chosen]
    if not selected: raise RuntimeError(f'No DoltHub chain for expiry {chosen}')
    spot=infer_spot(selected)
    expiry_days=(date.fromisoformat(chosen)-entry).days
    chain=[]
    for r in selected:
        strike=float(r['strike']); bid=float(r['bid']); ask=float(r['ask']); iv=float(r['vol'])
        if strike<=0 or bid<=0 or ask<=bid or iv<=0 or abs(strike-spot)/spot>0.30: continue
        typ=str(r['call_put']).lower()
        chain.append({'type':typ,'expiryDays':expiry_days,'strike':strike,'bid':bid,'ask':ask,
            'delta':float(r['delta']),'gamma':float(r['gamma']),'vega':float(r['vega']),'theta':float(r['theta']),
            'iv':iv,'volume':50,'openInterest':100,'identifier':_occ(ticker,chosen,typ,strike),
            'expiration':chosen,'mid':(bid+ask)/2})
    chain.sort(key=lambda q:(abs(q['strike']-spot),q['type']))
    chain=sorted(chain[:max_rows],key=lambda q:(q['strike'],q['type']))
    if not chain: raise RuntimeError('No usable DoltHub chain rows near spot')
    return {'ticker':ticker,'spot':spot,'expiry':chosen,'expiryDays':expiry_days,'chain':chain,'asOf':as_of,
            'source':'DoltHub free EOD (community)',
            'note':'Spot inferred by put-call parity. Volume/open interest unavailable in source; neutral liquidity assumed.'}

def fetch_chain(ticker,horizon_days=30,as_of=None,expiration=None):
    ticker=ticker.strip().upper()
    if not re.fullmatch(r'[A-Z][A-Z0-9.\-]{0,9}',ticker): raise ValueError('Invalid ticker')
    if not as_of: raise ValueError('DoltHub is EOD historical; pick a previous trading day')
    d=date.fromisoformat(as_of)
    if d>=date.today(): raise ValueError('Historical date must be before today')
    CACHE.mkdir(parents=True,exist_ok=True)
    cache=CACHE/f'{ticker}-{as_of}.json'
    if cache.exists():
        rows=json.loads(cache.read_text())
    else:
        rows=_query("SELECT date, expiration, strike, call_put, bid, ask, vol, delta, gamma, theta, vega "
                    f"FROM option_chain WHERE act_symbol='{ticker}' AND date='{as_of}' ORDER BY expiration, strike, call_put")
        if rows: cache.write_text(json.dumps(rows))
    return normalize(rows,ticker,as_of,horizon_days,expiration)
