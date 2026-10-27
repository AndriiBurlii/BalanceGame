from pathlib import Path
from bisect import bisect_right
import gzip, hashlib, json, re, statistics, sys

def parse(path):
    channels, names, now = {}, {}, 0
    with (gzip.open(path, 'rt') if path.suffix == '.gz' else path.open()) as stream:
        for line in stream:
            if line.startswith('$var'):
                fields = line.split(); channels[fields[3]] = []; names[fields[3]] = fields[4]
            elif line.startswith('#'): now = int(line[1:])
            elif line[:1] in ('0','1') and line[1:].strip() in channels:
                channels[line[1:].strip()].append((now,int(line[0])))
    return {names[k]: v for k,v in channels.items()}

def spans(events):
    result=[];start=None
    for t,v in events:
        if v:start=t
        elif start is not None:result.append((start,t));start=None
    return result

def describe(values,unit):
    return {'count':len(values),'min':min(values),'median':statistics.median(values),'max':max(values),'unit':unit}

def i2c(channels):
    events={}
    for name in ['SCL','SDA']:
        for t,v in channels[name]:events.setdefault(t,{})[name]=v
    scl=sda=1; transaction=None;bits=[];result=[]
    for t,updates in sorted(events.items()):
        old_scl,old_sda=scl,sda
        scl=updates.get('SCL',scl);sda=updates.get('SDA',sda)
        if old_sda==1 and sda==0 and old_scl==scl==1:
            if transaction:transaction['end_ns']=t;result.append(transaction)
            transaction={'start_ns':t,'bytes':[]};bits=[]
        elif old_sda==0 and sda==1 and old_scl==scl==1:
            if transaction:transaction['end_ns']=t;result.append(transaction)
            transaction=None;bits=[]
        elif old_scl==0 and scl==1 and transaction:
            bits.append((t,sda))
            if len(bits)==9:
                value=0
                for _,bit in bits[:8]:value=(value<<1)|bit
                transaction['bytes'].append({'value':value,'ack':bits[8][1]==0,'clock_ns':[x[0] for x in bits],'bits':[x[1] for x in bits]})
                bits=[]
    return result

def uart(events):
    times=[t for t,v in events];levels=[v for t,v in events]
    bit=1e9/115200
    at=lambda t:levels[max(0,bisect_right(times,t)-1)]
    frames=[];end=0
    for index,(t,v) in enumerate(events):
        if index==0 or v!=0 or events[index-1][1]!=1 or t<end:continue
        value=sum(at(t+(i+1.5)*bit)<<i for i in range(8))
        if at(t+9.5*bit)!=1:continue
        frames.append((t,value));end=t+9.5*bit
    lines=[];chars=bytearray();start=None
    for t,v in frames:
        if start is None:start=t
        if v==10:
            lines.append({'start_ns':start,'end_ns':t+int(10*bit),'text':chars.decode(errors='replace').strip()});chars.clear();start=None
        else:chars.append(v)
    return frames,lines

# Original VCD events determine timings; initial unknown levels are not measurements.
for argument in sys.argv[1:]:
    path=Path(argument)
    channels=parse(path)
    transactions=i2c(channels)
    frames,lines=uart(channels['UART_TX'])
    summary={'file':str(path),'events':sum(map(len,channels.values())),'transactions':len(transactions),'uart_lines':len(lines),'marker_period_ms':{},'button_response_ms':[]}
    for name in ['ADC_MARK','IMU_MARK']:
        times=[t for t,v in channels[name] if v]
        summary['marker_period_ms'][name]=describe([(b-a)/1e6 for a,b in zip(times,times[1:]) if a>100000000],'ms')
    for a,b in spans(channels['BUTTON']):
        if b-a<10000000:continue
        response=next((r for r in lines if a<=r['start_ns']<=b+100000000 and 'button=press' in r['text']),None)
        if response:summary['button_response_ms'].append((response['start_ns']-a)/1e6)
    _,received=uart(channels['UART_RX'])
    responses=[]
    for command in received:
        if command['text']!='status':continue
        response=next((r for r in lines if command['end_ns']<=r['start_ns']<command['end_ns']+1000000000 and r['text'].startswith('history=')),None)
        if response:responses.append((response['start_ns']-command['end_ns'])/1e6)
    summary['status_to_history_response_ms']=responses
    summary['address_nacks']=sum(bool(t['bytes'] and not t['bytes'][0]['ack']) for t in transactions)
    print(json.dumps(summary))
