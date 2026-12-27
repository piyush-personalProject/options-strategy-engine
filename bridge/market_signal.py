"""Underlying price-history signal inputs. Recommendation logic stays in C++."""
import json, math, statistics, urllib.request
from datetime import date, datetime, timezone
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
CACHE=ROOT/'data'/'cache'/'yahoo'

def _history(ticker):
    CACHE.mkdir(parents=True,exist_ok=True)
    path=CACHE/f'{ticker}.json'
    if path.exists() and (date.today()-date.fromtimestamp(path.stat().st_mtime)).days<1:
        return json.loads(path.read_text())
    url=f'https://query1.finance.yahoo.com/v8/finance/chart/{ticker}?range=1y&interval=1d'
    req=urllib.request.Request(url,headers={'User-Agent':'Mozilla/5.0'})
    with urllib.request.urlopen(req,timeout=20) as r: payload=json.load(r)
    result=payload['chart']['result'][0]
    quote=result['indicators']['quote'][0]
    rows=[]
    for ts,close,volume in zip(result['timestamp'],quote['close'],quote['volume']):
        if close:
            rows.append({'date':datetime.fromtimestamp(ts,timezone.utc).date().isoformat(),'close':float(close),'volume':float(volume or 0)})
    if len(rows)<60: raise RuntimeError(f'Not enough underlying history for {ticker}')
    path.write_text(json.dumps(rows))
    return rows

def _rsi(closes,period=14):
    gains=[];losses=[]
    for a,b in zip(closes[-period-1:-1],closes[-period:]):
        d=b-a;gains.append(max(d,0));losses.append(max(-d,0))
    avg_loss=statistics.mean(losses)
    if avg_loss==0:return 100.0
    return 100-100/(1+statistics.mean(gains)/avg_loss)

def fetch_signal(ticker,as_of=None):
    ticker=ticker.strip().upper()
    rows=_history(ticker)
    if as_of: rows=[r for r in rows if r['date']<=as_of]
    if len(rows)<60: raise RuntimeError(f'Not enough underlying history for {ticker} as of {as_of}')
    closes=[r['close'] for r in rows]; volumes=[r['volume'] for r in rows]
    spot=closes[-1]
    logrets=[math.log(b/a) for a,b in zip(closes[-21:-1],closes[-20:])]
    realized=statistics.pstdev(logrets)*math.sqrt(252) if len(logrets)>1 else 0
    sma20=statistics.mean(closes[-20:]);sma50=statistics.mean(closes[-50:])
    return {
      'ticker':ticker,'asOf':rows[-1]['date'],'spot':spot,
      'return5d':spot/closes[-6]-1,'return20d':spot/closes[-21]-1,
      'sma20Distance':spot/sma20-1,'sma50Distance':spot/sma50-1,
      'rsi14':_rsi(closes),'realizedVol20':realized,
      'volumeRatio':(statistics.mean(volumes[-5:])/statistics.mean(volumes[-20:])) if statistics.mean(volumes[-20:]) else 1,
      'source':'Yahoo Finance daily history (unofficial)'}


def fetch_path(ticker,start,end=None):
    rows=_history(ticker.strip().upper())
    rows=[r for r in rows if r['date']>=start and (end is None or r['date']<=end)]
    return rows
