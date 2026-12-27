import socket,sys,time
s=socket.socket(socket.AF_UNIX); s.connect(sys.argv[1]); time.sleep(.3); s.recv(9999)
for c in sys.argv[2:]: s.sendall((c+'\n').encode()); time.sleep(1.5)
print(s.recv(9999).decode('utf8','ignore')[-200:])
