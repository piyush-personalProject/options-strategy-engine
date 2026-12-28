#!/usr/bin/env python3
"""Local bridge: serves UI, calls C++ engine, Tiger live and MarketData delayed/historical adapters."""
import json, statistics, subprocess, sys, threading, uuid
from datetime import date, timedelta
from http.server import BaseHTTPRequestHandler, HTTPServer
from pathlib import Path
sys.path.insert(0, str(Path(__file__).parent))
from tiger_adapter import configured as tiger_configured, fetch_live_chain
from delayed_adapter import configured as delayed_configured, fetch_chain, fetch_stock_close
from dolthub_adapter import fetch_chain as fetch_dolthub_chain
from market_signal import fetch_signal, fetch_path

ROOT = Path(__file__).resolve().parents[1]
CANDIDATES = [ROOT/'build'/'ore_cli', ROOT/'build'/'Release'/'ore_cli.exe', ROOT/'build'/'ore_cli.exe', ROOT/'build'/'Debug'/'ore_cli.exe']

def exe():
    return next((p for p in CANDIDATES if p.exists()), None)

def run_engine(data):
    binary = exe()
    if binary is None:
        raise RuntimeError('Build first: cmake -S . -B build && cmake --build build --config Release')
    lines = [f"ticker {data['ticker']}", f"spot {data['spot']}", f"view {data.get('view','bullish')}", f"horizon {data.get('horizonDays',30)}",
             f"target {data.get('target',data['spot'])}", f"maxLoss {data.get('maxLossBudget',1000)}", f"ivPercentile {data.get('ivPercentile',50)}",
             f"risk {data.get('risk','balanced')}"]
    if data.get('auto'):
        sig=data['signal']
        lines.append('auto')
        lines.append('signal {return5d} {return20d} {sma20Distance} {sma50Distance} {rsi14} {realizedVol20} {volumeRatio} {flow}'.format(**sig,flow=1 if sig.get('flowAvailable',True) else 0))
    if data.get('path'):
        lines.append('path '+' '.join(str(x) for x in data['path']))
        lines.append(f"hedgeCostPerShare {data.get('hedgeCostPerShare',0.01)}")
    for q in data['chain']:
        lines.append('option {type} {expiryDays} {strike} {bid} {ask} {delta} {gamma} {vega} {theta} {iv} {volume} {openInterest}'.format(**q))
    out = subprocess.run([str(binary)], input='\n'.join(lines), text=True, capture_output=True, timeout=10, check=True)
    return json.loads(out.stdout)

def hedge_advice(data):
    binary=exe()
    if binary is None: raise RuntimeError('Build first')
    lines=['hedge',f"portfolio {data['spot']} {data['delta']} {data['gamma']} {data['vega']} {data['theta']}",
           f"limits {data.get('deltaBand',100)} {data.get('vegaLimit',700)} {data.get('thetaLimit',250)} {data.get('costBps',5)}"]
    out=subprocess.run([str(binary)],input='\n'.join(lines),text=True,capture_output=True,timeout=10,check=True)
    return json.loads(out.stdout)

def auto_recommend(data):
    ticker=data['ticker'].strip().upper(); horizon=int(data.get('horizonDays',30))
    as_of=data.get('entryDate') or data.get('asOf') or None
    if as_of:
        source=data.get('source','dolthub')
        fetch=fetch_dolthub_chain if source=='dolthub' else fetch_chain
        entry=fetch(ticker,horizon,as_of=as_of)
        flow_available=(source!='dolthub')
    else:
        live_source=data.get('liveSource','tiger')
        entry=fetch_live_chain(ticker,horizon) if live_source=='tiger' else fetch_chain(ticker,horizon,as_of=None)
        flow_available=True
    signal=fetch_signal(ticker,as_of=as_of)
    signal['flowAvailable']=flow_available
    request={**data,'ticker':ticker,'spot':entry['spot'],'chain':entry['chain'],'auto':True,'signal':signal,
             'horizonDays':horizon,'maxLossBudget':float(data.get('maxLossBudget',1000)),'risk':data.get('risk','balanced')}
    result=run_engine(request)
    return {**result,'spot':entry['spot'],'expiry':entry['expiry'],'source':entry['source'],
            'asOf':as_of,'signal':signal,'chain':entry['chain']}

def scanner(data):
    tickers=[]
    for raw in str(data.get('tickers','')).replace(',', ' ').split():
        t=raw.strip().upper()
        if t and t not in tickers: tickers.append(t)
    if not tickers: raise ValueError('Enter at least one ticker')
    if len(tickers)>20: raise ValueError('Scanner supports up to 20 tickers per run')
    results=[]; errors=[]
    for ticker in tickers:
        try:
            result=auto_recommend({**data,'ticker':ticker})
            top=result['recommendations'][0] if result['recommendations'] else None
            results.append({'ticker':ticker,'spot':result['spot'],'expiry':result['expiry'],'source':result['source'],
                            'decision':result.get('decision'),'signal':result.get('signal'),'topRecommendation':top,
                            'activityScore':(result.get('decision') or {}).get('activityScore',0)})
        except Exception as exc:
            errors.append({'ticker':ticker,'error':str(exc)})
    results.sort(key=lambda x:x['activityScore'],reverse=True)
    return {'results':results,'errors':errors,'note':'Activity score ranks attention, not buy quality. Click ticker to confirm in Analyzer. Earnings calendar not included yet.'}

def backtest(data):
    entry_date = data['entryDate']
    horizon = int(data.get('horizonDays', 30))
    exit_date = data.get('benchmarkDate') or data.get('exitDate')
    if not exit_date: raise ValueError('Benchmark date is required for historical benchmark; omit it only for live benchmark')
    if date.fromisoformat(exit_date) <= date.fromisoformat(entry_date):
        raise ValueError('Exit date must be after entry date')
    if date.fromisoformat(exit_date) >= date.today():
        raise ValueError('Exit date must be a past trading day for a completed backtest')
    source = data.get('source','dolthub')
    fetch = fetch_dolthub_chain if source=='dolthub' else fetch_chain
    entry = fetch(data['ticker'], horizon, as_of=entry_date)
    signal = fetch_signal(data['ticker'], as_of=entry_date)
    signal['flowAvailable'] = (source != 'dolthub')
    rows=fetch_path(data['ticker'],entry_date,exit_date); path=[entry['spot']*r['close']/rows[0]['close'] for r in rows] if rows else []
    request = {**data, 'spot': entry['spot'], 'chain': entry['chain'], 'auto': True, 'signal': signal, 'path': path}
    result = run_engine(request)
    if not result['recommendations']:
        return {'entry': entry, 'exitDate': exit_date, 'recommendations': [], 'backtest': []}
    # Exit chain for same expiration; if expired/unavailable, value legs intrinsically from underlying close.
    try:
        exit_chain = fetch(data['ticker'], horizon, as_of=exit_date, expiration=entry['expiry'])
        exit_by_id = {q['identifier']: q for q in exit_chain['chain']}
        exit_spot = exit_chain['spot']
    except Exception as exc:
        if entry['expiry'] and date.fromisoformat(exit_date) >= date.fromisoformat(entry['expiry']):
            exit_by_id = {}
            exit_spot = fetch_stock_close(data['ticker'], exit_date) if source!='dolthub' else (_ for _ in ()).throw(RuntimeError('DoltHub exit after expiry needs underlying close; choose exit on/before expiry'))
        else:
            raise RuntimeError(f'Exit chain unavailable for {exit_date}; choose an earlier fully-closed session or check plan. {exc}') from exc
    evaluated=evaluate(entry,result,{'chain':list(exit_by_id.values())},exit_spot,float(data.get('feePerContract',0)),'benchmark chain')
    return {'ticker': data['ticker'], 'entryDate': entry_date, 'exitDate': exit_date, 'benchmarkDate': exit_date,
            'benchmarkType':'historical', 'entrySpot': entry['spot'], 'exitSpot': exit_spot, 'expiry': entry['expiry'],
            'daysHeld':(date.fromisoformat(exit_date)-date.fromisoformat(entry_date)).days,
            'underlyingMovePct':100*(exit_spot/entry['spot']-1),
            'source': entry['source'], 'entrySource': entry['source'], 'benchmarkSource': exit_chain.get('source', entry['source']) if isinstance(exit_chain,dict) else entry['source'], 'decision': result.get('decision'), 'signal': signal, 'recommendations': evaluated,
            'note': 'Historical recommendation frozen from entry-date chain, marked on benchmark date. Mid PnL optimistic; conservative PnL crosses bid/ask at entry and exit, plus fees.'}

def evaluate(entry, result, exit_chain, exit_spot, fee_per_contract=0, mark_label='exit chain'):
    entry_by_key={(q['type'],q['strike'],q['expiryDays']):q for q in entry['chain']}
    exit_by_key={(q['type'],q['strike']):q for q in (exit_chain or {}).get('chain',[])}
    evaluated=[]
    for rec in result['recommendations']:
        exit_value=exit_conservative=entry_conservative=0.0; marks=[]
        for leg in rec['legs']:
            sign=1 if leg['action']=='Buy' else -1
            entry_q=entry_by_key.get((leg['type'].lower(),leg['strike'],leg['expiryDays']),{})
            exit_q=exit_by_key.get((leg['type'].lower(),leg['strike']))
            if exit_q:
                mark=exit_q.get('mid',(exit_q['bid']+exit_q['ask'])/2)
                conservative_mark=exit_q['bid'] if sign>0 else exit_q['ask']
                method=f'{mark_label} mid'
            else:
                mark=conservative_mark=max(exit_spot-leg['strike'],0) if leg['type']=='Call' else max(leg['strike']-exit_spot,0)
                method='intrinsic at exit spot'
            entry_mark=entry_q.get('ask',leg['mid']) if sign>0 else entry_q.get('bid',leg['mid'])
            entry_conservative += sign*entry_mark*100
            exit_value += sign*mark*100
            exit_conservative += sign*conservative_mark*100
            marks.append({'identifier':entry_q.get('identifier'),'action':leg['action'],'type':leg['type'],'strike':leg['strike'],'expiryDays':leg['expiryDays'],'entryMid':leg['mid'],'exitMark':mark,'method':method})
        contracts=rec['contracts']; fees=contracts*len(rec['legs'])*fee_per_contract*2
        pnl=contracts*(exit_value-rec['netDebit'])-fees
        conservative_pnl=contracts*(exit_conservative-entry_conservative)-fees
        evaluated.append({**rec,'exitValuePerStructure':exit_value,'pnl':pnl,
            'conservativePnl':conservative_pnl,
            'returnOnMaxLossPct':100*pnl/(contracts*rec['maxLoss']) if rec['maxLoss'] else 0,
            'conservativeReturnOnMaxLossPct':100*conservative_pnl/(contracts*rec['maxLoss']) if rec['maxLoss'] else 0,
            'exitMarks':marks})
    return evaluated

def benchmark_live(data):
    entry_date=data['entryDate']; horizon=int(data.get('horizonDays',30))
    source=data.get('source','dolthub'); live_source=data.get('liveSource','tiger')
    fetch=fetch_dolthub_chain if source=='dolthub' else fetch_chain
    entry=fetch(data['ticker'],horizon,as_of=entry_date)
    signal=fetch_signal(data['ticker'],as_of=entry_date)
    signal['flowAvailable']=(source!='dolthub')
    rows=fetch_path(data['ticker'],entry_date); path=[entry['spot']*r['close']/rows[0]['close'] for r in rows] if rows else []
    result=run_engine({**data,'spot':entry['spot'],'chain':entry['chain'],'auto':True,'signal':signal,'path':path})
    if date.fromisoformat(entry['expiry']) < date.today():
        raise RuntimeError('Recommended expiry already passed; use historical backtest to expiry/exit date instead of live benchmark')
    if live_source=='tiger':
        live=fetch_live_chain(data['ticker'],horizon,expiration=entry['expiry'])
    else:
        live=fetch_chain(data['ticker'],horizon,as_of=None,expiration=entry['expiry'])
    evaluated=evaluate(entry,result,live,live['spot'],float(data.get('feePerContract',0)),'live chain')
    return {'ticker':data['ticker'],'entryDate':entry_date,'exitDate':'live','benchmarkDate':None,'benchmarkType':'live','entrySpot':entry['spot'],
        'exitSpot':live['spot'],'expiry':entry['expiry'],'source':entry['source'],'entrySource':entry['source'],'benchmarkSource':live['source'],'liveSource':live['source'],
        'daysHeld':(date.today()-date.fromisoformat(entry_date)).days,
        'underlyingMovePct':100*(live['spot']/entry['spot']-1),
        'decision':result.get('decision'),'signal':signal,'recommendations':evaluated,
        'note':'Historical recommendation frozen from entry-date chain, marked against live/delayed chain for same expiry. Mid PnL is optimistic; conservative PnL buys entry at ask/bid and exits long legs at bid, short legs at ask, plus fees. Slippage beyond spread not included.'}


def benchmark(data):
    if data.get('benchmarkDate') or data.get('exitDate'):
        return backtest(data)
    return benchmark_live(data)

def add_trading_days(start, days):
    d=date.fromisoformat(start); added=0
    while added<days:
        d+=timedelta(days=1)
        if d.weekday()<5: added+=1
    return d.isoformat()

def summarize_cohort(samples, skipped):
    def agg(rows):
        if not rows: return {'n':0}
        cons=[r['conservativePnl'] for r in rows]
        return {'n':len(rows),'winRatePct':100*sum(1 for x in cons if x>0)/len(rows),
                'avgConservativePnl':statistics.mean(cons),'medianConservativePnl':statistics.median(cons),
                'worstConservativePnl':min(cons),'bestConservativePnl':max(cons),
                'avgMidPnl':statistics.mean([r['pnl'] for r in rows]),
                'avgConservativeReturnPct':statistics.mean([r['conservativeReturnOnMaxLossPct'] for r in rows])}
    buckets={}
    for label,lo,hi in [('<60',0,60),('60-70',60,70),('70-80',70,80),('80+',80,1000)]:
        buckets[label]=agg([r for r in samples if lo<=r['score']<hi])
    by_view={}; by_strategy={}
    for r in samples:
        by_view.setdefault(r['view'],[]).append(r); by_strategy.setdefault(r['strategy'],[]).append(r)
    return {'summary':agg(samples),'skipped':len(skipped),'scoreBuckets':buckets,
            'byView':{k:agg(v) for k,v in by_view.items()},
            'byStrategy':{k:agg(v) for k,v in by_strategy.items()}}

def cohort(data, progress=None):
    tickers=[]
    for raw in str(data.get('tickers','AAPL,NVDA,MSFT,AMZN,META,GOOGL,TSLA,AMD,SPY,QQQ')).replace(',',' ').split():
        t=raw.strip().upper()
        if t and t not in tickers: tickers.append(t)
    if not tickers: raise ValueError('Enter at least one ticker')
    if len(tickers)>20: raise ValueError('Cohort supports up to 20 tickers')
    holding=int(data.get('holdingTradingDays',5))
    if holding<1 or holding>30: raise ValueError('Holding trading days must be 1-30')
    entry_dates=data.get('entryDates') or []
    if not entry_dates:
        latest=data.get('latestEntryDate') or '2026-12-16'; count=int(data.get('entryCount',12))
        if count<1 or count>52: raise ValueError('Entry count must be 1-52')
        base=date.fromisoformat(latest)
        entry_dates=[(base-timedelta(days=7*i)).isoformat() for i in reversed(range(count))]
    samples=[]; skipped=[]; total=len(tickers)*len(entry_dates); done=0
    for ticker in tickers:
        for entry_date in entry_dates:
            benchmark_date=add_trading_days(entry_date,holding); done+=1
            if progress: progress(done,total,ticker,entry_date,benchmark_date)
            try:
                result=backtest({**data,'ticker':ticker,'entryDate':entry_date,'benchmarkDate':benchmark_date})
                if not result['recommendations']:
                    skipped.append({'ticker':ticker,'entryDate':entry_date,'benchmarkDate':benchmark_date,'reason':'No recommendation passed filters'}); continue
                rec=result['recommendations'][0]; decision=result.get('decision') or {}
                samples.append({'ticker':ticker,'entryDate':entry_date,'benchmarkDate':benchmark_date,
                    'view':decision.get('view'),'confidence':decision.get('confidence'),'directionScore':decision.get('directionScore'),
                    'activityScore':decision.get('activityScore'),'strategy':rec.get('strategy'),'exactStrategy':rec.get('exactStrategy'),
                    'score':rec.get('score'),'scoreComponents':rec.get('scoreComponents'),'contracts':rec.get('contracts'),
                    'netDebit':rec.get('netDebit'),'maxLoss':rec.get('contracts',1)*rec.get('maxLoss',0),
                    'pnl':rec.get('pnl'),'conservativePnl':rec.get('conservativePnl'),
                    'returnOnMaxLossPct':rec.get('returnOnMaxLossPct'),
                    'conservativeReturnOnMaxLossPct':rec.get('conservativeReturnOnMaxLossPct'),
                    'legs':rec.get('legs'),'exitMarks':rec.get('exitMarks')})
            except Exception as exc:
                skipped.append({'ticker':ticker,'entryDate':entry_date,'benchmarkDate':benchmark_date,'reason':str(exc)})
    return {'tickers':tickers,'entryDates':entry_dates,'holdingTradingDays':holding,
            'samples':samples,'skippedSamples':skipped,**summarize_cohort(samples,skipped),
            'note':'Cohort: frozen #1 recommendation per ticker/entry date, marked +holding trading days. Conservative PnL crosses bid/ask both ways minus fees and is headline. EOD marks, not intraday fills. Past cohort does not prove future profit.'}


COHORT_JOBS={}
def cohort_start(data):
    job_id=str(uuid.uuid4())
    COHORT_JOBS[job_id]={'status':'running','done':0,'total':0,'message':'Starting cohort…','result':None,'error':None}
    def progress(done,total,ticker,entry_date,benchmark_date):
        COHORT_JOBS[job_id].update({'done':done,'total':total,'message':f'Sample {done}/{total} · {ticker} entry {entry_date} → benchmark {benchmark_date}'})
    def run():
        try:
            result=cohort(data,progress=progress)
            COHORT_JOBS[job_id].update({'status':'done','result':result,'message':'Cohort complete'})
        except Exception as exc:
            COHORT_JOBS[job_id].update({'status':'error','error':str(exc),'message':'Cohort failed'})
    threading.Thread(target=run,daemon=True).start()
    return {'jobId':job_id,'status':'running'}

class H(BaseHTTPRequestHandler):
    def send_json(self, obj, code=200):
        body = json.dumps(obj).encode(); self.send_response(code)
        self.send_header('Content-Type','application/json'); self.send_header('Content-Length',str(len(body))); self.end_headers(); self.wfile.write(body)
    def read_json(self):
        return json.loads(self.rfile.read(int(self.headers.get('Content-Length',0))))
    def do_GET(self):
        if self.path.startswith('/api/cohort/status'):
            from urllib.parse import urlparse,parse_qs
            job_id=parse_qs(urlparse(self.path).query).get('id',[''])[0]
            self.send_json(COHORT_JOBS.get(job_id,{'status':'error','error':'Unknown cohort job'}))
        elif self.path == '/api/status':
            self.send_json({'tigerConfigured': tiger_configured(), 'delayedConfigured': delayed_configured()})
        elif self.path in ('/','/index.html'):
            body = (ROOT/'ui'/'index.html').read_bytes(); self.send_response(200)
            self.send_header('Content-Type','text/html; charset=utf-8'); self.send_header('Content-Length',str(len(body))); self.end_headers(); self.wfile.write(body)
        else:
            self.send_json({'error':'not found'},404)
    def do_POST(self):
        try:
            data = self.read_json()
            if self.path == '/api/tiger/chain':
                self.send_json(fetch_live_chain(data['ticker'], int(data.get('horizonDays',30))))
            elif self.path == '/api/dolthub/chain':
                self.send_json(fetch_dolthub_chain(data['ticker'], int(data.get('horizonDays',30)), as_of=data.get('asOf')))
            elif self.path == '/api/delayed/chain':
                self.send_json(fetch_chain(data['ticker'], int(data.get('horizonDays',30)), as_of=data.get('asOf') or None))
            elif self.path == '/api/auto-recommend':
                self.send_json(auto_recommend(data))
            elif self.path == '/api/scanner':
                self.send_json(scanner(data))
            elif self.path == '/api/cohort/start':
                self.send_json(cohort_start(data))
            elif self.path == '/api/cohort':
                self.send_json(cohort(data))
            elif self.path == '/api/benchmark':
                self.send_json(benchmark(data))
            elif self.path == '/api/benchmark-live':
                self.send_json(benchmark_live(data))
            elif self.path == '/api/backtest':
                self.send_json(backtest(data))
            elif self.path == '/api/hedge-advice':
                self.send_json(hedge_advice(data))
            elif self.path == '/api/recommend':
                self.send_json(run_engine(data))
            else:
                self.send_json({'error':'not found'},404)
        except Exception as e:
            self.send_json({'error':str(e)},400)
    def log_message(self,*args): pass

if __name__ == '__main__':
    print('Options Strategy Engine: http://127.0.0.1:8765')
    HTTPServer(('127.0.0.1',8765),H).serve_forever()
