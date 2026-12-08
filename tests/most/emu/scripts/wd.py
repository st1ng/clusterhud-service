import os,signal,subprocess,sys,time
lim=int(sys.argv[1]); out=open(sys.argv[2],'w')
p=subprocess.Popen(sys.argv[3:],stdout=out,stderr=subprocess.STDOUT,start_new_session=True)
t=time.time()
while p.poll() is None and time.time()-t<lim: time.sleep(1)
if p.poll() is None:
    print('WATCHDOG: killing group',file=out,flush=True)
    os.killpg(p.pid,signal.SIGTERM); time.sleep(3)
    try: os.killpg(p.pid,signal.SIGKILL)
    except Exception: pass
