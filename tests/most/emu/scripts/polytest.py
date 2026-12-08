# throwaway: after clusterhud's guidance, send show-arrow + clear + a 7-point arrow (as the emulator's own demo sends polygons) to 82/0
import json,socket,struct,sys,time
S='/private/tmp/claude-501/s/615484711586/scratchpad/mostcheck'
port=int(sys.argv[1])
s=socket.socket(socket.AF_INET,socket.SOCK_DGRAM)
def send(fkt,data):
    s.sendto(struct.pack('>HBBHBH',0x100,0x82,0,fkt,6,len(data))+bytes(data),('127.0.0.1',port)); print('sent %x %s'%(fkt,bytes(data).hex()),flush=True); time.sleep(1.5)
pts=[(60,15),(80,35),(68,35),(68,60),(52,60),(52,35),(40,35)]
send(0x204,[0,5,1])
send(0x220,[0,5])
d=[0,5,0,0,3,len(pts)]
for x,y in pts: d+=[x>>8,x&255,y>>8,y&255]
send(0x21D,d)
send(0x204,[0,5,1])
